// A small frame around CLAP, so that a plug-in is its knobs and its sound. Copy it, change it, or use the CLAP headers
// (include/clap) or any framework that builds CLAP plug-ins instead: WELLE only sees the finished .clap file.
//
//   struct Mine { static constexpr Knob knobs[] = ...; float knob[n]; void reset(); void note(...); void process(...); };
//   WELLE_PLUGIN(Mine, "org.example.mine", "Mine", CLAP_PLUGIN_FEATURE_INSTRUMENT)
//
// The sound thread calls note, set and process. Allocate nothing there, lock nothing, open no file.
#pragma once
#include <atomic>
#include <clap/clap.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

constexpr double kRate = 44100.0;   // WELLE's rate, always; at most 64 frames a block

struct Knob { const char* name; double lo, hi, start; const char* unit; };

// What process() may send out: notes, for a MIDI plug-in.
struct NotesOut {
    const clap_output_events* to;
    void send(bool on, int key, double velocity, uint32_t frame) const {
        clap_event_note e{};
        e.header = {sizeof e, frame, CLAP_CORE_EVENT_SPACE_ID, uint16_t(on ? CLAP_EVENT_NOTE_ON : CLAP_EVENT_NOTE_OFF), 0};
        e.note_id = -1;
        e.port_index = 0;
        e.channel = 0;
        e.key = int16_t(key);
        e.velocity = velocity;
        to->try_push(to, &e.header);
    }
};
struct Song { bool playing; double beat, bpm; };   // beat: quarter notes since the start

template <class T, const clap_plugin_descriptor* D, bool kIn, bool kOut>
struct Frame {
    clap_plugin plugin{};
    T it{};
    std::atomic<double> value[sizeof(T::knobs) / sizeof(Knob)];
    static constexpr uint32_t kKnobs = sizeof(T::knobs) / sizeof(Knob);
    static Frame* of(const clap_plugin* p) { return static_cast<Frame*>(p->plugin_data); }

    static void events(const clap_plugin* p, const clap_input_events* in, const NotesOut& out, uint32_t from, uint32_t to) {
        for (uint32_t i = 0; i < in->size(in); i++) {
            const clap_event_header* h = in->get(in, i);
            if (h->space_id != CLAP_CORE_EVENT_SPACE_ID || h->time < from || h->time >= to) continue;
            if (h->type == CLAP_EVENT_PARAM_VALUE) {
                const auto* v = reinterpret_cast<const clap_event_param_value*>(h);
                if (v->param_id < kKnobs) of(p)->value[v->param_id] = v->value, of(p)->it.knob[v->param_id] = float(v->value);
            } else if (h->type == CLAP_EVENT_NOTE_ON || h->type == CLAP_EVENT_NOTE_OFF) {
                const auto* n = reinterpret_cast<const clap_event_note*>(h);
                if (n->key >= 0 && n->key < 128) of(p)->it.note(h->type == CLAP_EVENT_NOTE_ON, n->key, n->velocity, h->time, out);
            } else if (h->type == CLAP_EVENT_NOTE_CHOKE) {
                of(p)->it.reset();
            }
        }
    }
    static clap_process_status process(const clap_plugin* p, const clap_process* pr) {
        const Song song{pr->transport && (pr->transport->flags & CLAP_TRANSPORT_IS_PLAYING), pr->transport ? double(pr->transport->song_pos_beats) / double(CLAP_BEATTIME_FACTOR) : 0.0,
                        pr->transport ? pr->transport->tempo : 120.0};
        const NotesOut out{pr->out_events};
        events(p, pr->in_events, out, 0, pr->frames_count);
        const float* l = kIn ? pr->audio_inputs[0].data32[0] : nullptr;
        const float* r = kIn ? pr->audio_inputs[0].data32[1] : nullptr;
        of(p)->it.process(l, r, kOut ? pr->audio_outputs[0].data32[0] : nullptr, kOut ? pr->audio_outputs[0].data32[1] : nullptr, int(pr->frames_count), song, out);
        return CLAP_PROCESS_CONTINUE;
    }

    static const void* extension(const clap_plugin*, const char* id) {
        static const clap_plugin_params params{
            [](const clap_plugin*) -> uint32_t { return kKnobs; },
            [](const clap_plugin*, uint32_t i, clap_param_info* o) {
                if (i >= kKnobs) return false;
                std::memset(o, 0, sizeof *o);
                o->id = i;
                o->flags = CLAP_PARAM_IS_AUTOMATABLE;
                std::snprintf(o->name, sizeof o->name, "%s", T::knobs[i].name);
                o->min_value = T::knobs[i].lo, o->max_value = T::knobs[i].hi, o->default_value = T::knobs[i].start;
                return true;
            },
            [](const clap_plugin* p, clap_id i, double* v) { return i < kKnobs && (*v = of(p)->value[i], true); },
            [](const clap_plugin*, clap_id i, double v, char* o, uint32_t n) { return i < kKnobs && std::snprintf(o, n, "%.2f%s", v, T::knobs[i].unit) > 0; },
            [](const clap_plugin*, clap_id, const char* t, double* v) { char* e; return *v = std::strtod(t, &e), e != t; },
            [](const clap_plugin* p, const clap_input_events* in, const clap_output_events* out) { events(p, in, NotesOut{out}, 0, 1u << 30); }};
        static const clap_plugin_audio_ports ports{
            [](const clap_plugin*, bool in) -> uint32_t { return in ? kIn : kOut; },
            [](const clap_plugin*, uint32_t i, bool in, clap_audio_port_info* o) {
                if (i || !(in ? kIn : kOut)) return false;
                std::memset(o, 0, sizeof *o);
                o->channel_count = 2, o->port_type = CLAP_PORT_STEREO, o->flags = CLAP_AUDIO_PORT_IS_MAIN, o->in_place_pair = CLAP_INVALID_ID;
                return true;
            }};
        static const clap_plugin_note_ports notes{
            [](const clap_plugin*, bool in) -> uint32_t { return in ? !kIn : !kOut; },
            [](const clap_plugin*, uint32_t i, bool, clap_note_port_info* o) {
                if (i) return false;
                std::memset(o, 0, sizeof *o);
                o->supported_dialects = o->preferred_dialect = CLAP_NOTE_DIALECT_CLAP;
                return true;
            }};
        static const clap_plugin_state state{
            [](const clap_plugin* p, const clap_ostream* s) {
                double v[kKnobs];
                for (uint32_t i = 0; i < kKnobs; i++) v[i] = of(p)->value[i];
                return s->write(s, v, sizeof v) == int64_t(sizeof v);
            },
            [](const clap_plugin* p, const clap_istream* s) {
                double v[kKnobs];
                if (s->read(s, v, sizeof v) != int64_t(sizeof v)) return false;
                for (uint32_t i = 0; i < kKnobs; i++) of(p)->value[i] = v[i], of(p)->it.knob[i] = float(v[i]);
                return true;
            }};
        if (!std::strcmp(id, CLAP_EXT_PARAMS)) return &params;
        if (!std::strcmp(id, CLAP_EXT_AUDIO_PORTS)) return &ports;
        if (!std::strcmp(id, CLAP_EXT_NOTE_PORTS)) return &notes;
        if (!std::strcmp(id, CLAP_EXT_STATE)) return &state;
        return nullptr;
    }
    static const clap_plugin* create(const clap_plugin_factory*, const clap_host*, const char* id) {
        if (std::strcmp(id, D->id)) return nullptr;
        auto* f = new Frame;
        for (uint32_t i = 0; i < kKnobs; i++) f->value[i] = T::knobs[i].start, f->it.knob[i] = float(T::knobs[i].start);
        f->it.reset();
        f->plugin = {D, f, [](const clap_plugin*) { return true; }, [](const clap_plugin* p) { delete of(p); }, [](const clap_plugin*, double rate, uint32_t, uint32_t) { return rate == kRate; },
                     [](const clap_plugin*) {}, [](const clap_plugin*) { return true; }, [](const clap_plugin*) {}, [](const clap_plugin* p) { of(p)->it.reset(); }, process, extension, [](const clap_plugin*) {}};
        return &f->plugin;
    }
};

#define WELLE_PLUGIN(Type, id, name, feature, has_input, has_output)                                                        \
    static const char* const kFeatures[] = {feature, nullptr};                                                              \
    extern const clap_plugin_descriptor kDescriptor;                                                                        \
    const clap_plugin_descriptor kDescriptor{CLAP_VERSION_INIT, id, name, "", "", "", "", "1", "", kFeatures};             \
    static const clap_plugin_factory kFactory{[](const clap_plugin_factory*) -> uint32_t { return 1; },                    \
        [](const clap_plugin_factory*, uint32_t i) -> const clap_plugin_descriptor* { return i ? nullptr : &kDescriptor; }, \
        Frame<Type, &kDescriptor, has_input, has_output>::create};                                                          \
    extern "C" CLAP_EXPORT const clap_plugin_entry clap_entry{CLAP_VERSION_INIT, [](const char*) { return true; }, [] {},  \
        [](const char* f) -> const void* { return std::strcmp(f, CLAP_PLUGIN_FACTORY_ID) ? nullptr : &kFactory; }};
