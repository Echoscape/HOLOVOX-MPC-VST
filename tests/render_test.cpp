// Renders each mode / program to WAV in /tmp/holovox_*.wav and checks levels and finiteness.
#define private public
#include "../src/HoloVox.cpp"
#undef private
#include <cstdio>
#include <chrono>

static void wav (const char* path, const std::vector<float>& L, const std::vector<float>& R)
{
    std::FILE* f = std::fopen (path, "wb"); const uint32_t n = (uint32_t) L.size(), sr = 44100, bytes = n * 4;
    auto u32 = [&] (uint32_t v) { std::fwrite (&v, 4, 1, f); }; auto u16 = [&] (uint16_t v) { std::fwrite (&v, 2, 1, f); };
    std::fwrite ("RIFF", 1, 4, f); u32 (36 + bytes); std::fwrite ("WAVEfmt ", 1, 8, f); u32 (16); u16 (1); u16 (2); u32 (sr); u32 (sr * 4); u16 (4); u16 (16);
    std::fwrite ("data", 1, 4, f); u32 (bytes);
    for (uint32_t i = 0; i < n; ++i) { int16_t a = (int16_t) std::lround (std::clamp (L[i], -1.0f, 1.0f) * 32767), b = (int16_t) std::lround (std::clamp (R[i], -1.0f, 1.0f) * 32767); u16 ((uint16_t) a); u16 ((uint16_t) b); }
    std::fclose (f);
}

struct Ev { double beat; int note, vel; };

static double render (HoloVox& h, const std::vector<Ev>& evs, double beats, const char* path, double& peakOut)
{
    const double bpm = 120, sr = 44100; const int block = 128;
    const int total = (int) (beats * 60 / bpm * sr);
    std::vector<float> L (total), R (total); float bl[block], br[block]; float* outs[2] = { bl, br };
    double ppq = 0, sum = 0, peak = 0; size_t next = 0; bool bad = false;
    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < total; i += block)
    {
        const int n = std::min (block, total - i);
        std::vector<mpc::MidiEvent> m;
        while (next < evs.size() && evs[next].beat < ppq + n * bpm / 60 / sr)
        {
            mpc::MidiEvent e; e.size = 3; e.sampleOffset = std::clamp ((int) ((evs[next].beat - ppq) * 60 / bpm * sr), 0, n - 1);
            e.data[0] = evs[next].vel ? 0x90 : 0x80; e.data[1] = (uint8_t) evs[next].note; e.data[2] = (uint8_t) evs[next].vel; m.push_back (e); ++next;
        }
        mpc::ProcessContext c; c.outputs = outs; c.numOutputs = 2; c.numFrames = n; c.midi = m.data(); c.numMidiEvents = (int) m.size();
        c.transport.valid = c.transport.playing = c.transport.ppqValid = c.transport.tempoValid = true; c.transport.bpm = bpm; c.transport.ppqPos = ppq;
        h.process (c);
        for (int k = 0; k < n; ++k) { L[i + k] = bl[k]; R[i + k] = br[k]; if (! std::isfinite (bl[k])) bad = true; sum += bl[k] * bl[k]; peak = std::max (peak, (double) std::fabs (bl[k])); }
        ppq += n * bpm / 60 / sr;
    }
    const double cpu = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / (total / sr);
    wav (path, L, R);
    peakOut = peak;
    std::printf ("%-34s rms %.3f peak %.3f cpu %.2f%%%s\n", path, std::sqrt (sum / total), peak, cpu * 100, bad ? "  NaN!" : "");
    return std::sqrt (sum / total);
}

int main()
{
    std::vector<Ev> melody; { const int notes[] = { 67, 69, 71, 72, 74, 72, 71, 69 }; for (int i = 0; i < 8; ++i) { melody.push_back ({ i * 1.0, notes[i], 100 }); melody.push_back ({ i * 1.0 + 0.85, notes[i], 0 }); } }
    std::vector<Ev> chords { { 0, 60, 90 }, { 0, 64, 90 }, { 0, 67, 90 }, { 3.8, 60, 0 }, { 3.8, 64, 0 }, { 3.8, 67, 0 }, { 4, 57, 90 }, { 4, 60, 90 }, { 4, 64, 90 }, { 7.8, 57, 0 }, { 7.8, 60, 0 }, { 7.8, 64, 0 } };
    double peak; int fails = 0;
    for (int pi = 0; pi < 8; ++pi)
    {
        HoloVox h; h.prepare (44100, 128); h.setProgram (pi);
        const int mode = h.getInt (kMode);
        char path[128]; std::snprintf (path, sizeof (path), "/tmp/holovox_%d.wav", pi);
        const double rms = render (h, mode == kSingMono ? melody : chords, 9, path, peak);
        if (rms < 0.01 || peak > 1.0) ++fails;
    }
    // vowel check: sustained Choir vowels at 220 Hz, dry
    for (int v = 1; v <= 5; ++v)
    {
        HoloVox h; h.prepare (44100, 128);
        h.set (kMode, kChoir); h.set (kChoirVowel, (float) v); h.set (kUnison, 1); h.set (kVibrato, 0); h.set (kChorus, 0); h.set (kDelayMix, 0); h.set (kReverbMix, 0); h.set (kBreath, 0); h.set (kAttack, 5);
        char path[128]; std::snprintf (path, sizeof (path), "/tmp/holovox_vowel%d.wav", v);
        render (h, { { 0, 57, 100 }, { 3.5, 57, 0 } }, 4, path, peak);
    }
    // lyric display + phrase count
    HoloVox h; std::string s; h.formatValue (kLyric, 0, s); std::printf ("phrases %zu, lyric label '%s'\n", h.phrases.size(), s.c_str());
    for (int p : { 7, 17, 21, 37 }) { h.set (kPhrase, (float) p); h.formatValue (kPhrase, (float) p, s); std::string l; h.formatValue (kLyric, 0, l); std::printf ("  %s -> %s\n", s.c_str(), l.c_str()); }
    return fails;
}
