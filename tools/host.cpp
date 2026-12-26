// A small CLAP host for checking a plug-in on a PC, the way WELLE plays it: 44.1 kHz, 64 frames a block, no window, no
// audio device. tools/check.py runs it; by hand:
//
//   host list  <file.clap>      the plug-ins in the file and their parameters, as KNOB lines to copy into plugin.txt
//   host sounds <folder>        fills in the knob values of every line of sounds.txt
//   host run   <folder> <wav>   plays every sound and says what WELLE would stumble over; writes what was heard
#include <algorithm>
#include <chrono>
#include <clap/clap.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace {

constexpr int kFrames = 64;
constexpr double kRate = 44100.0;
constexpr const char* kPresetLoadCompat = "clap.preset-load.draft/2";
bool sound_thread = false, want_main = false;
const clap_plugin* P = nullptr;
const clap_plugin_params* params = nullptr;

struct Sound { std::string name, file, rest; };
struct Info { std::string name, kind = "SYNTH", file, clap; long knob[16] = {}; bool set[16] = {}; std::vector<std::pair<std::string, std::string>> env; };

std::string trim(std::string s) {
    while (!s.empty() && std::strchr(" \t\r\n", s.back())) s.pop_back();
    size_t i = 0;
    while (i < s.size() && std::strchr(" \t", s[i])) i++;
    return s.substr(i);
}
[[noreturn]] void die(const std::string& why) {
    std::printf("FAIL %s\n", why.c_str());
    std::exit(1);
}

// The host the plug-in sees. It has what WELLE's has, and nothing else.
const clap_host_thread_check kThreads{[](const clap_host*) { return !sound_thread; }, [](const clap_host*) { return sound_thread; }};
const clap_host_log kLog{[](const clap_host*, clap_log_severity, const char* t) { std::fprintf(stderr, "plug-in: %s\n", t); }};
const clap_host_params kParams{[](const clap_host*, clap_param_rescan_flags) {}, [](const clap_host*, clap_id, clap_param_clear_flags) {}, [](const clap_host*) {}};
const clap_host_state kState{[](const clap_host*) {}};
const clap_host_latency kLatency{[](const clap_host*) {}};
const clap_host kHost{CLAP_VERSION_INIT, nullptr, "WELLE check", "WELLE", "", "1",
                      [](const clap_host*, const char* id) -> const void* {
                          if (!std::strcmp(id, CLAP_EXT_THREAD_CHECK)) return &kThreads;
                          if (!std::strcmp(id, CLAP_EXT_LOG)) return &kLog;
                          if (!std::strcmp(id, CLAP_EXT_PARAMS)) return &kParams;
                          if (!std::strcmp(id, CLAP_EXT_STATE)) return &kState;
                          if (!std::strcmp(id, CLAP_EXT_LATENCY)) return &kLatency;
                          return nullptr;
                      },
                      [](const clap_host*) {}, [](const clap_host*) {}, [](const clap_host*) { want_main = true; }};

const clap_plugin_factory* open_file(const std::string& path) {
    void* so = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!so) die(std::string("does not load: ") + dlerror());
    const auto* e = static_cast<const clap_plugin_entry*>(dlsym(so, "clap_entry"));
    if (!e || !clap_version_is_compatible(e->clap_version) || !e->init(path.c_str())) die("no CLAP plug-in, or one that does not start");
    const auto* f = static_cast<const clap_plugin_factory*>(e->get_factory(CLAP_PLUGIN_FACTORY_ID));
    if (!f) die("the file has no plug-in");
    return f;
}
void open_plugin(const clap_plugin_factory* f, const char* id) {
    P = f->create_plugin(f, &kHost, id);
    if (!P || !P->init(P)) die(std::string("the file has no plug-in ") + id + ", or it does not start");
    params = static_cast<const clap_plugin_params*>(P->get_extension(P, CLAP_EXT_PARAMS));
}

Info read_info(const std::string& folder) {
    Info o;
    std::ifstream in(folder + "/plugin.txt");
    std::string line;
    if (!std::getline(in, line) || trim(line) != "WELLE PLUGIN 1") die("plugin.txt: the first line is not WELLE PLUGIN 1");
    while (std::getline(in, line)) {
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = trim(line.substr(0, eq)), v = trim(line.substr(eq + 1));
        if (k == "NAME") o.name = v;
        else if (k == "KIND") o.kind = v;
        else if (k == "FILE") o.file = v;
        else if (k == "CLAP") o.clap = v;
        else if (k.rfind("ENV ", 0) == 0) o.env.push_back({k.substr(4), v});
        else if (k.rfind("KNOB ", 0) == 0) {
            const int n = std::atoi(k.c_str() + 5);
            if (n >= 1 && n <= 15) o.set[n] = true, o.knob[n] = long(std::strtoul(v.c_str(), nullptr, 10));
        }
    }
    return o;
}
std::vector<Sound> read_sounds(const std::string& folder) {
    std::vector<Sound> o;
    std::ifstream in(folder + "/sounds.txt");
    for (std::string line; std::getline(in, line);) {
        const size_t a = line.find('|'), b = a == std::string::npos ? a : line.find('|', a + 1);
        if (a == std::string::npos) continue;
        o.push_back({trim(line.substr(0, a)), trim(b == std::string::npos ? line.substr(a + 1) : line.substr(a + 1, b - a - 1)), ""});
    }
    return o;
}

// --- playing ---------------------------------------------------------------------------------------------------
union Event { clap_event_header h; clap_event_note note; clap_event_param_value value; };
struct Player {
    std::vector<Event> in;
    std::vector<clap_event_note> out;
    std::vector<std::vector<std::vector<float>>> data[2];
    std::vector<std::vector<float*>> at[2];
    std::vector<clap_audio_buffer> port[2];
    double beat = 0;
    int64_t steady = 0;
    double worst = 0, total = 0;
    long blocks = 0;

    void ports() {
        const auto* a = static_cast<const clap_plugin_audio_ports*>(P->get_extension(P, CLAP_EXT_AUDIO_PORTS));
        for (int d = 0; d < 2; d++)
            for (uint32_t i = 0; a && i < a->count(P, d == 0); i++) {
                clap_audio_port_info info{};
                a->get(P, i, d == 0, &info);
                data[d].push_back(std::vector<std::vector<float>>(info.channel_count, std::vector<float>(kFrames)));
            }
        for (int d = 0; d < 2; d++) {
            for (auto& p : data[d]) {
                at[d].emplace_back();
                for (auto& c : p) at[d].back().push_back(c.data());
            }
            for (auto& p : at[d]) port[d].push_back({p.data(), nullptr, uint32_t(p.size()), 0, 0});
        }
    }
    void note(bool on, int key, double velocity) {
        Event e{};
        e.note.header = {sizeof e.note, 0, CLAP_CORE_EVENT_SPACE_ID, uint16_t(on ? CLAP_EVENT_NOTE_ON : CLAP_EVENT_NOTE_OFF), 0};
        e.note.note_id = -1, e.note.key = int16_t(key), e.note.velocity = velocity;
        in.push_back(e);
    }
    void knob(clap_id id, double v) {
        Event e{};
        e.value.header = {sizeof e.value, 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_VALUE, 0};
        e.value.param_id = id, e.value.note_id = -1, e.value.port_index = e.value.channel = e.value.key = -1, e.value.value = v;
        in.push_back(e);
    }
    void block(const std::function<void(float*, float*)>& feed = nullptr) {
        for (auto& p : data[0])
            for (auto& c : p) std::fill(c.begin(), c.end(), 0.f);
        if (feed && !data[0].empty()) feed(at[0][0][0], at[0][0][data[0][0].size() > 1 ? 1 : 0]);
        const clap_input_events ie{&in, [](const clap_input_events* l) { return uint32_t(static_cast<std::vector<Event>*>(l->ctx)->size()); },
                                   [](const clap_input_events* l, uint32_t i) -> const clap_event_header* { return &(*static_cast<std::vector<Event>*>(l->ctx))[i].h; }};
        const clap_output_events oe{&out, [](const clap_output_events* l, const clap_event_header* h) {
                                        if (h->space_id == CLAP_CORE_EVENT_SPACE_ID && (h->type == CLAP_EVENT_NOTE_ON || h->type == CLAP_EVENT_NOTE_OFF))
                                            static_cast<std::vector<clap_event_note>*>(l->ctx)->push_back(*reinterpret_cast<const clap_event_note*>(h));
                                        return true;
                                    }};
        clap_event_transport t{};
        t.header = {sizeof t, 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_TRANSPORT, 0};
        t.flags = CLAP_TRANSPORT_HAS_TEMPO | CLAP_TRANSPORT_HAS_BEATS_TIMELINE | CLAP_TRANSPORT_IS_PLAYING;
        t.tempo = 120, t.song_pos_beats = clap_beattime(beat * double(CLAP_BEATTIME_FACTOR));
        clap_process pr{};
        pr.steady_time = steady, pr.frames_count = kFrames, pr.transport = &t;
        pr.audio_inputs = port[0].data(), pr.audio_inputs_count = uint32_t(port[0].size());
        pr.audio_outputs = port[1].data(), pr.audio_outputs_count = uint32_t(port[1].size());
        pr.in_events = &ie, pr.out_events = &oe;
        sound_thread = true;
        const auto t0 = std::chrono::steady_clock::now();
        if (P->process(P, &pr) == CLAP_PROCESS_ERROR) die("process() says it failed");
        const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
        sound_thread = false;
        in.clear();
        worst = std::max(worst, us), total += us, blocks++;
        beat += kFrames / kRate * 2, steady += kFrames;
        if (want_main) want_main = false, P->on_main_thread(P);
    }
};

struct Bytes { std::vector<char> v; size_t at = 0; };
int64_t put(const clap_ostream* s, const void* b, uint64_t n) {
    auto& v = static_cast<Bytes*>(s->ctx)->v;
    v.insert(v.end(), static_cast<const char*>(b), static_cast<const char*>(b) + n);
    return int64_t(n);
}
int64_t get(const clap_istream* s, void* b, uint64_t n) {
    auto& r = *static_cast<Bytes*>(s->ctx);
    const size_t k = std::min(size_t(n), r.v.size() - r.at);
    std::memcpy(b, r.v.data() + r.at, k);
    r.at += k;
    return int64_t(k);
}
Bytes start_state;
bool from_state(Bytes b) {
    const auto* st = static_cast<const clap_plugin_state*>(P->get_extension(P, CLAP_EXT_STATE));
    const clap_istream is{&b, get};
    return st && !b.v.empty() && st->load(P, &is);
}
// "" is the sound the plug-in starts with; else a preset file of its own, or a state it saved.
bool load(const std::string& folder, const std::string& file, Player& p) {
    bool ok;
    if (file.empty()) ok = start_state.v.empty() || from_state(start_state);
    else {
        const std::string path = folder + "/" + file;
        const auto* pl = static_cast<const clap_plugin_preset_load*>(P->get_extension(P, CLAP_EXT_PRESET_LOAD));
        if (!pl) pl = static_cast<const clap_plugin_preset_load*>(P->get_extension(P, kPresetLoadCompat));
        ok = pl && pl->from_location(P, CLAP_PRESET_DISCOVERY_LOCATION_FILE, path.c_str(), nullptr);
        if (!ok) {
            std::ifstream in(path, std::ios::binary);
            std::stringstream b;
            b << in.rdbuf();
            const std::string s = b.str();
            ok = from_state({{s.begin(), s.end()}});
        }
    }
    for (int i = 0; i < 60; i++) {   // many plug-ins take a sound in over the next blocks
        p.block();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return ok;
}

bool find_param(clap_id id, clap_param_info& o) {
    for (uint32_t i = 0; params && i < params->count(P); i++)
        if (params->get_info(P, i, &o) && o.id == id) return true;
    return false;
}

void start(const std::string& folder, Info& info, Player& p) {
    info = read_info(folder);
    for (auto& e : info.env) setenv(e.first.c_str(), (folder + "/" + e.second).c_str(), 1);
    open_plugin(open_file(folder + "/" + info.file), info.clap.c_str());
    if (!P->activate(P, kRate, 1, kFrames)) die("does not play at 44100 Hz");
    if (const auto* st = static_cast<const clap_plugin_state*>(P->get_extension(P, CLAP_EXT_STATE))) {
        const clap_ostream os{&start_state, put};
        if (!st->save(P, &os)) start_state = {};
    }
    p.ports();
    sound_thread = true;
    if (!P->start_processing(P)) die("start_processing() says it failed");
    sound_thread = false;
}

int list(const char* path) {
    const clap_plugin_factory* f = open_file(path);
    for (uint32_t i = 0; i < f->get_plugin_count(f); i++) {
        const clap_plugin_descriptor* d = f->get_plugin_descriptor(f, i);
        std::printf("CLAP = %s\n# %s", d->id, d->name);
        for (const char* const* t = d->features; t && *t; t++) std::printf(", %s", *t);
        std::puts("");
        open_plugin(f, d->id);
        for (uint32_t k = 0; params && k < params->count(P); k++) {
            clap_param_info in{};
            if (params->get_info(P, k, &in) && !(in.flags & (CLAP_PARAM_IS_HIDDEN | CLAP_PARAM_IS_READONLY))) std::printf("KNOB ? = %u %s\n", in.id, in.name);
        }
        P->destroy(P);
    }
    return 0;
}

int sounds(const std::string& folder) {
    Info info;
    Player p;
    start(folder, info, p);
    std::vector<Sound> all = read_sounds(folder);
    if (all.empty()) all.push_back({"START", "", ""});
    std::string text;
    for (const Sound& s : all) {
        if (!load(folder, s.file, p)) die("sound " + s.name + " does not load: " + s.file);
        text += s.name + " | " + s.file + " |";
        for (int k = 1; k <= 15; k++) {
            clap_param_info in{};
            double v = 0;
            float x = 0;
            if (info.set[k] && find_param(clap_id(info.knob[k]), in) && params->get_value(P, in.id, &v) && in.max_value > in.min_value) x = float((v - in.min_value) / (in.max_value - in.min_value));
            char b[16];
            std::snprintf(b, sizeof b, " %.4f", double(std::min(1.f, std::max(0.f, x))));
            text += b;
        }
        text += "\n";
    }
    std::ofstream(folder + "/sounds.txt") << text;
    std::printf("%zu sounds\n", all.size());
    return 0;
}

void write_wav(const char* path, const std::vector<float>& x) {
    std::ofstream o(path, std::ios::binary);
    const uint32_t bytes = uint32_t(x.size() * 2), rate = 44100, h[] = {36 + bytes};
    const auto u32 = [&](uint32_t v) { o.write(reinterpret_cast<const char*>(&v), 4); };
    const auto u16 = [&](uint16_t v) { o.write(reinterpret_cast<const char*>(&v), 2); };
    o.write("RIFF", 4), u32(h[0]), o.write("WAVEfmt ", 8), u32(16), u16(1), u16(2), u32(rate), u32(rate * 4), u16(4), u16(16), o.write("data", 4), u32(bytes);
    for (float v : x) u16(uint16_t(int16_t(std::lround(std::min(1.f, std::max(-1.f, v)) * 32767))));
}

int run(const std::string& folder, const char* wav) {
    Info info;
    Player p;
    start(folder, info, p);
    int bad = 0;
    const auto fault = [&](const std::string& s) { std::printf("FAIL %s\n", s.c_str()), bad++; };
    const bool synth = info.kind == "SYNTH", effect = info.kind == "EFFECT", notes = info.kind == "NOTES";
    if (!synth && !effect && !notes) die("KIND is not SYNTH, EFFECT or NOTES");
    if (!notes && p.port[1].empty()) die("it has no sound output");
    if (effect && p.port[0].empty()) die("an EFFECT without a sound input");
    if (const auto* l = static_cast<const clap_plugin_latency*>(P->get_extension(P, CLAP_EXT_LATENCY)); l && l->get(P)) std::printf("note  it is %u frames late: WELLE does not move the other tracks to match, so it is for the MASTER slots\n", l->get(P));
    for (int k = 1; k <= 15; k++) {
        clap_param_info in{};
        if (info.set[k] && !find_param(clap_id(info.knob[k]), in)) fault("KNOB " + std::to_string(k) + ": the plug-in has no parameter " + std::to_string(info.knob[k]));
    }
    std::vector<Sound> all = read_sounds(folder);
    if (all.empty()) fault("no sounds.txt, or none in it: run host sounds");
    std::vector<float> heard;
    int silent = 0;
    for (const Sound& s : all) {
        if (!load(folder, s.file, p)) {
            fault("sound " + s.name + " does not load");
            continue;
        }
        float peak = 0;
        long broken = 0;
        int held[128] = {};
        size_t sent = 0;
        p.worst = p.total = 0, p.blocks = 0;
        const int blocks = int(3 * kRate / kFrames);
        double phase = 0;
        for (int b = 0; b < blocks; b++) {
            for (const int key : {48, 55, 60, 64}) {
                if (!effect && b == 10) p.note(true, key, .8);
                if (!effect && b == blocks / 2) p.note(false, key, 0);
            }
            if (b % 7 == 3)   // the knobs move while it plays
                for (int k = 1; k <= 15; k++)
                    if (clap_param_info in{}; b > blocks / 4 && b < blocks / 3 && info.set[k] && find_param(clap_id(info.knob[k]), in)) {
                        double v = in.default_value;
                        params->get_value(P, in.id, &v);
                        p.knob(in.id, v);
                    }
            p.block(!effect ? std::function<void(float*, float*)>() : [&](float* l, float* r) {
                for (int i = 0; i < kFrames; i++, phase += 110 / kRate) l[i] = r[i] = b < blocks / 2 ? .3f * float(2 * (phase - std::floor(phase)) - 1) : 0.f;
            });
            for (const auto& e : p.out)
                if (e.key >= 0 && e.key < 128) held[e.key] = e.header.type == CLAP_EVENT_NOTE_ON, sent++;
            p.out.clear();
            if (notes) continue;
            const float *l = p.at[1][0][0], *r = p.at[1][0][p.at[1][0].size() > 1 ? 1 : 0];
            for (int i = 0; i < kFrames; i++) {
                broken += !std::isfinite(l[i]) || !std::isfinite(r[i]);
                const float a = std::max(std::fabs(l[i]), std::fabs(r[i]));
                if (std::isfinite(a)) peak = std::max(peak, a);
                heard.push_back(l[i]), heard.push_back(r[i]);
            }
        }
        const double mean = p.total / double(p.blocks);
        std::printf("%-18s peak %5.1f dB  %6.1f us a block, longest %6.1f\n", s.name.c_str(), 20 * std::log10(std::max(1e-6f, peak)), mean, p.worst);
        if (broken) fault(s.name + ": " + std::to_string(broken) + " samples are no numbers");
        if (peak > 4) fault(s.name + ": louder than +12 dB");
        if (!notes && peak < 1e-4f) silent++;
        if (notes && !sent) silent++;
        if (std::count(held, held + 128, 1)) fault(s.name + ": a note is still on 1.5 s after the last key was let go");
        // A block lasts 1451 us. The Maschine+ is about three times slower than a PC of 2020; half a block there is plenty.
        if (mean > 240) std::printf("note  %s: about %.0f %% of a core of the Maschine+ (estimated, three times this PC)\n", s.name.c_str(), mean * 3 / 14.51);
    }
    if (silent) std::printf("note  %d of %zu sounds were silent on C3, G3, C4, E4\n", silent, all.size());
    if (!all.empty() && silent == int(all.size())) fault("every sound is silent");
    if (wav && !heard.empty()) write_wav(wav, heard);
    sound_thread = true;
    P->stop_processing(P);
    sound_thread = false;
    P->deactivate(P);
    P->destroy(P);
    std::puts(bad ? "NOT READY" : "READY");
    return bad != 0;
}

}  // namespace

int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IOLBF, 0);
    if (argc == 3 && !std::strcmp(argv[1], "list")) return list(argv[2]);
    if (argc == 3 && !std::strcmp(argv[1], "sounds")) return sounds(argv[2]);
    if (argc >= 3 && !std::strcmp(argv[1], "run")) return run(argv[2], argc > 3 ? argv[3] : nullptr);
    std::puts("host list <file.clap> | host sounds <folder> | host run <folder> [out.wav]");
    return 2;
}
