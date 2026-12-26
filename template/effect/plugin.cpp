// A small effect to start from: an echo in time with the song.
#include "../plugin.hpp"

struct Echo {
    enum { beats, feedback, tone, mix };
    static constexpr Knob knobs[] = {{"Time", .125, 2, .75, " bt"}, {"Feedback", 0, .95, .45, ""}, {"Tone", 0, 1, .6, ""}, {"Mix", 0, 1, .4, ""}};
    static constexpr int kLine = 1 << 17;   // 3 s, taken when the plug-in is made and never again
    float knob[4];
    float line[2][kLine], low[2];
    int at;

    void reset() { std::memset(line, 0, sizeof line), low[0] = low[1] = 0, at = 0; }
    void note(bool, int, double, uint32_t, const NotesOut&) {}
    void process(const float* il, const float* ir, float* l, float* r, int n, const Song& song, const NotesOut&) {
        const int back = std::max(1, std::min(kLine - 1, int(kRate * 60.0 / std::max(20.0, song.bpm) * knob[beats])));
        const float a = .05f + .95f * knob[tone] * knob[tone];
        for (int i = 0; i < n; i++) {
            const float in[2] = {il[i], ir[i]};
            float out[2];
            for (int c = 0; c < 2; c++) {
                low[c] += a * (line[c][(at - back) & (kLine - 1)] - low[c]);
                line[c][at] = in[c] + knob[feedback] * low[c];
                out[c] = in[c] * (1.f - knob[mix]) + low[c] * knob[mix];
            }
            l[i] = out[0], r[i] = out[1];
            at = (at + 1) & (kLine - 1);
        }
    }
};
WELLE_PLUGIN(Echo, "org.example.small-echo", "Small Echo", CLAP_PLUGIN_FEATURE_AUDIO_EFFECT, true, true)
