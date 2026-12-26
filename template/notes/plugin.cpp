// A small MIDI plug-in to start from: every note, and one some semitones away, softer. Notes go in and come out; each one
// that was sent on has to be sent off again.
#include "../plugin.hpp"

struct Twin {
    enum { away, softer };
    static constexpr Knob knobs[] = {{"Interval", -24, 24, 7, " st"}, {"Level", 0, 1, .6, ""}};
    float knob[2];
    int other[128];   // what each key's second note is; -1 none

    void reset() { for (int& o : other) o = -1; }
    void note(bool on, int key, double velocity, uint32_t frame, const NotesOut& out) {
        out.send(on, key, velocity, frame);
        if (other[key] >= 0) out.send(false, other[key], 0, frame), other[key] = -1;
        const int to = key + int(std::lround(knob[away]));
        if (on && to >= 0 && to < 128 && to != key) out.send(true, other[key] = to, std::fmax(.01, velocity * knob[softer]), frame);
    }
    void process(const float*, const float*, float*, float*, int, const Song&, const NotesOut&) {}
};
WELLE_PLUGIN(Twin, "org.example.small-twin", "Small Twin", CLAP_PLUGIN_FEATURE_NOTE_EFFECT, false, false)
