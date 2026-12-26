// A small synth to start from: eight voices, a saw through a low-pass, attack and release.
#include "../plugin.hpp"

struct Synth {
    enum { cutoff, attack, release, detune, volume };
    static constexpr Knob knobs[] = {{"Cutoff", 0, 1, .6, ""}, {"Attack", .001, 2, .005, " s"}, {"Release", .005, 4, .3, " s"}, {"Detune", 0, 50, 7, " ct"}, {"Level", 0, 1, .7, ""}};
    float knob[5];
    struct Voice { int key; bool down; double phase[2]; float env, low[2]; float velocity; } voice[8];

    void reset() { std::memset(voice, 0, sizeof voice); }
    void note(bool on, int key, double velocity, uint32_t, const NotesOut&) {
        if (!on) {
            for (Voice& v : voice)
                if (v.key == key) v.down = false;
            return;
        }
        Voice* best = &voice[0];   // the quietest
        for (Voice& v : voice)
            if (v.env < best->env) best = &v;
        best->key = key, best->down = true, best->velocity = float(velocity);
    }
    void process(const float*, const float*, float* l, float* r, int n, const Song&, const NotesOut&) {
        std::memset(l, 0, sizeof(float) * size_t(n));
        std::memset(r, 0, sizeof(float) * size_t(n));
        const float up = 1.f / float(kRate * knob[attack]), down = std::exp(-5.f / float(kRate * knob[release]));
        const float hz = 60.f * std::exp2(knob[cutoff] * 8.f), a = 1.f - std::exp(-6.2832f * hz / float(kRate));
        for (Voice& v : voice) {
            if (!v.down && v.env < 1e-5f) continue;
            const double f = 440.0 * std::exp2((v.key - 69) / 12.0), step[2] = {f / kRate, f * std::exp2(knob[detune] / 1200.0) / kRate};
            for (int i = 0; i < n; i++) {
                v.env = v.down ? std::fmin(1.f, v.env + up) : v.env * down;
                for (int c = 0; c < 2; c++) {
                    v.phase[c] += step[c];
                    v.phase[c] -= std::floor(v.phase[c]);
                    v.low[c] += a * (float(2.0 * v.phase[c] - 1.0) - v.low[c]);
                }
                const float g = .3f * knob[volume] * v.velocity * v.env;
                l[i] += g * v.low[0], r[i] += g * v.low[1];
            }
        }
    }
};
WELLE_PLUGIN(Synth, "org.example.small-synth", "Small Synth", CLAP_PLUGIN_FEATURE_INSTRUMENT, false, true)
