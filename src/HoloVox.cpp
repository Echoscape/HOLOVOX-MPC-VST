// HoloVox - a singing vocal-synth instrument for the MPC, by ECHOSCAPE.
//
// Four ways to play (Mode):
//   Sing Mono  every note sings the next syllable of the lyric phrase, legato with a springy glide
//   Sing Poly  the same, polyphonic: a chord sings one syllable together
//   Choir      held vowel pads ("aah", "ooh"...) with unison voices
//   Chop       hold notes and the voice chops the phrase in a tempo-synced rhythm (hyperpop vocal chops)
// Lyrics: 36 built-in phrases, plus your own: one phrase per line in any .txt file in
// "<drive>/HoloVox/Lyrics" (use hyphens to split syllables: "for-ev-er").
// Voices: Angel, Pop, Kid, Boy, Deep, Robo. FX: drive, crush, filter, chorus, synced delay, reverb.
// Macros: Breath, Robot, Space, Glitter.

#include "mpc_plugin.h"
#include "Effects.h"
#include "Phonemes.h"
#include "VoxSynth.h"

#include <dirent.h>
#include <sys/stat.h>

namespace {

enum P
{
    kOutput = 0, kMode, kPhrase, kVoice, kFormant, kBreath, kVibrato, kVibRate, kGlide, kAttack, kRelease,
    kConsonants, kUnison, kDetune, kChoirVowel, kChopPattern, kChopRate, kChopGate, kChopPitch,
    kDrive, kCrush, kFilterType, kCutoff, kReso, kChorus, kDelayMix, kDelayTime, kDelayFb, kReverbMix, kReverbSize,
    kMacroBreath, kMacroRobot, kMacroSpace, kMacroGlitter, kLyric, kNumParams
};
enum Mode { kSingMono = 0, kSingPoly, kChoir, kChop };
constexpr int kMaxPhrases = 256;
constexpr int kVoices = 32;

const char* kChopPatterns[] = {
    "x.x.x.x.x.x.x.x.", "xxxxxxxxxxxxxxxx", "x..x..x.x..x..x.", "x.xx.x.xx.x.x.xx", "xx.x.xx.xx.x.xx.", "x...x...x.x.x...",
    "x..x.x..x..x.x.x", "xxx.xxx.xxx.x.x.", "x.x.xxx.x.x.xxx.", "x......x..x.....", "x.xxx.xxx.xxx.xx", "xxxx..xxxx..xx.x" };
const char* kChopNames[] = { "8ths", "Machine Gun", "Tresillo", "Bounce", "Skippy", "Half Step", "Dembow-ish", "Triplets",
                             "Stutter", "Sparse", "Glitch Run", "Rush" };
constexpr int kNumPatterns = 12;

std::string parentDir (const std::string& p) { const size_t i = p.find_last_of ('/'); return (i == std::string::npos || i == 0) ? std::string() : p.substr (0, i); }
std::string baseName (const std::string& p) { const size_t i = p.find_last_of ('/'); return i == std::string::npos ? p : p.substr (i + 1); }

void findText (const std::string& dir, std::vector<std::string>& out, int depth = 0)
{
    if (depth > 2) return;
    DIR* d = opendir (dir.c_str());
    if (! d) return;
    std::vector<std::string> files, dirs;
    while (dirent* e = readdir (d))
    {
        const std::string n = e->d_name;
        if (n.empty() || n[0] == '.') continue;
        const std::string full = dir + "/" + n;
        struct stat st {};
        if (stat (full.c_str(), &st) != 0) continue;
        if (S_ISDIR (st.st_mode)) dirs.push_back (full);
        else if (n.size() > 4 && (n.compare (n.size() - 4, 4, ".txt") == 0 || n.compare (n.size() - 4, 4, ".TXT") == 0)) files.push_back (full);
    }
    closedir (d);
    std::sort (files.begin(), files.end()); std::sort (dirs.begin(), dirs.end());
    out.insert (out.end(), files.begin(), files.end());
    for (auto& s : dirs) findText (s, out, depth + 1);
}

uint32_t hashText (const std::string& s) { uint32_t h = 2166136261u; for (char c : s) h = (h ^ (uint8_t) c) * 16777619u; return h; }

} // namespace

class HoloVox : public mpc::Plugin
{
public:
    HoloVox() : mpc::Plugin (makeInfo())
    {
        std::vector<std::string> chars; for (int i = 0; i < vox::kNumCharacters; ++i) chars.push_back (vox::character (i).name);
        std::vector<std::string> pats (kChopNames, kChopNames + kNumPatterns);
        addParam (mpc::floatParam ("output", "Output", -24.0f, 12.0f, 0.0f, "dB", 1));
        addParam (mpc::choiceParam ("mode", "Mode", { "Sing Mono", "Sing Poly", "Choir", "Chop" }, 0));
        addParam (mpc::intParam ("phrase", "Phrase", 1, kMaxPhrases, 6));
        addParam (mpc::choiceParam ("voice", "Voice", chars, 1));
        addParam (mpc::floatParam ("formant", "Formant", -12.0f, 12.0f, 0.0f, "st", 1));
        addParam (mpc::floatParam ("breath", "Breath", 0.0f, 100.0f, 15.0f, "%", 0));
        addParam (mpc::floatParam ("vibrato", "Vibrato", 0.0f, 100.0f, 30.0f, "ct", 0));
        addParam (mpc::floatParam ("vib_rate", "Vib Rate", 3.0f, 8.0f, 5.6f, "Hz", 1));
        addParam (mpc::floatParam ("glide", "Glide", 0.0f, 400.0f, 70.0f, "ms", 0));
        addParam (mpc::logParam ("attack", "Attack", 1.0f, 1500.0f, 8.0f, "ms", 0));
        addParam (mpc::logParam ("release", "Release", 20.0f, 3000.0f, 180.0f, "ms", 0));
        addParam (mpc::floatParam ("consonants", "Consonants", 0.0f, 100.0f, 80.0f, "%", 0));
        addParam (mpc::intParam ("unison", "Unison", 1, 4, 1));
        addParam (mpc::floatParam ("detune", "Detune", 0.0f, 50.0f, 12.0f, "ct", 0));
        addParam (mpc::choiceParam ("choir_vowel", "Choir Vowel", { "Auto", "Aah", "Eh", "Ee", "Oh", "Ooh" }, 0));
        addParam (mpc::choiceParam ("chop_pattern", "Chop Pattern", pats, 0));
        addParam (mpc::choiceParam ("chop_rate", "Chop Rate", { "1/8", "1/16", "1/16T", "1/32" }, 1));
        addParam (mpc::floatParam ("chop_gate", "Chop Gate", 10.0f, 100.0f, 70.0f, "%", 0));
        addParam (mpc::choiceParam ("chop_pitch", "Chop Pitch", { "Off", "Octave Up", "Octave Jump", "Fifths", "Random" }, 0));
        addParam (mpc::floatParam ("drive", "Drive", 0.0f, 100.0f, 0.0f, "%", 0));
        addParam (mpc::floatParam ("crush", "Crush", 0.0f, 100.0f, 0.0f, "%", 0));
        addParam (mpc::choiceParam ("filter", "Filter", { "Off", "Low Pass", "High Pass", "Band Pass" }, 0));
        addParam (mpc::logParam ("cutoff", "Cutoff", 60.0f, 18000.0f, 6000.0f, "Hz", 0));
        addParam (mpc::floatParam ("reso", "Reso", 0.0f, 100.0f, 20.0f, "%", 0));
        addParam (mpc::floatParam ("chorus", "Chorus", 0.0f, 100.0f, 20.0f, "%", 0));
        addParam (mpc::floatParam ("delay_mix", "Delay", 0.0f, 100.0f, 10.0f, "%", 0));
        addParam (mpc::choiceParam ("delay_time", "Delay Time", { "1/16", "1/8", "1/8D", "1/4", "1/4D", "1/2" }, 2));
        addParam (mpc::floatParam ("delay_fb", "Delay Fdbk", 0.0f, 90.0f, 35.0f, "%", 0));
        addParam (mpc::floatParam ("reverb_mix", "Reverb", 0.0f, 100.0f, 20.0f, "%", 0));
        addParam (mpc::floatParam ("reverb_size", "Reverb Size", 0.0f, 100.0f, 55.0f, "%", 0));
        addParam (mpc::floatParam ("m_breath", "Breath Macro", 0.0f, 100.0f, 0.0f, "%", 0));
        addParam (mpc::floatParam ("m_robot", "Robot Macro", 0.0f, 100.0f, 0.0f, "%", 0));
        addParam (mpc::floatParam ("m_space", "Space Macro", 0.0f, 100.0f, 0.0f, "%", 0));
        addParam (mpc::floatParam ("m_glitter", "Glitter Macro", 0.0f, 100.0f, 0.0f, "%", 0));
        { mpc::Param p = mpc::intParam ("lyric", "Lyric", 0, 999, 0); p.automatable = false; addParam (p); }

        loadPhrases();
        for (int v = 0; v < vox::kNumVowels; ++v) { vowelSyl[v].v1 = v; vowelSyl[v].text = vox::vowelName (v); }

        //                           out mode phr voice fmt brth vib rate glide att  rel  cons uni det cv pat rate gate pit drv crs flt cut   res cho dly dt fb  rev size mB mR mS mG
        program ("Pop Star",       { 0,  0,   6,  1,    0,  15,  30, 5.6f, 70,  8,  180, 80,  1,  12, 0, 0,  1,  70,  0,  0,  0,  0,  6000, 20, 20, 10, 2, 35, 20, 55,  0, 0, 0, 0 });
        program ("Angel Choir",    { 0,  2,   2,  0,    0,  25,  25, 5.2f, 120, 300, 900, 0,  4,  18, 1, 0,  1,  70,  0,  0,  0,  1,  9000, 10, 40, 15, 3, 40, 45, 80,  30, 0, 40, 20 });
        program ("Hyper Chops",    { 0,  3,   7,  2,    2,  5,   0,  5.6f, 0,   2,  60,  90, 1,  12, 0, 3,  1,  60,  2,  25, 15, 0,  6000, 20, 30, 20, 1, 30, 15, 40,  0, 60, 0, 40 });
        program ("Robo Idol",      { 0,  0,   21, 5,    0,  0,   0,  5.6f, 15,  4,  120, 80,  2,  8,  0, 0,  1,  70,  0,  10, 20, 0,  6000, 20, 25, 15, 2, 35, 20, 50,  0, 100, 0, 30 });
        program ("Kira Kira",      { 0,  1,   20, 2,    1,  10,  35, 6.0f, 60,  6,  250, 80,  2,  10, 0, 0,  1,  70,  0,  0,  0,  0,  6000, 20, 35, 20, 2, 40, 30, 60,  0, 0, 30, 70 });
        program ("Deep Monk Pad",  { 0,  2,   5,  4,    -2, 10,  15, 4.8f, 100, 500, 1500, 0, 3,  16, 5, 0,  1,  70,  0,  0,  0,  1,  2500, 25, 30, 10, 3, 30, 50, 90,  20, 0, 50, 0 });
        program ("Solfege Lead",   { 0,  0,   17, 1,    0,  10,  40, 5.6f, 90,  10, 200, 90,  1,  12, 0, 0,  1,  70,  0,  0,  0,  0,  6000, 20, 15, 10, 2, 35, 25, 55,  0, 0, 0, 0 });
        program ("Glitter Gun",    { 0,  3,   29, 0,    3,  20,  0,  5.6f, 0,   2,  80,  80,  2,  15, 0, 1,  3,  50,  1,  0,  30, 2,  400,  20, 40, 25, 0, 40, 20, 40,  0, 40, 30, 80 });
        updateLyricLabel();
    }

    void prepare (double sampleRate, int) override
    {
        sr = sampleRate;
        drive.prepare (sr); chorus.prepare (sr); delay.prepare (sr); reverb.prepare (sr); limiter.prepare (sr);
        limiter.set (-1.0, 0.0);
        reset();
    }

    void reset() override
    {
        for (auto& v : voices) v.active = false;
        drive.reset(); chorus.reset(); delay.reset(); reverb.clear();
        fL.reset(); fR.reset();
        held.clear(); heldCount = 0; monoStack = 0; lyricPos = 0; idleSamples = 0; lastOnSample = -1000000; clock = 0; chopStep = -1;
    }

    // ------------------------------------------------------------------ audio
    void process (mpc::ProcessContext& ctx) override
    {
        const int n = ctx.numFrames;
        if (ctx.numOutputs < 2) return;
        float* L = ctx.outputs[0]; float* R = ctx.outputs[1];
        std::fill (L, L + n, 0.0f); std::fill (R, R + n, 0.0f);

        const auto& t = ctx.transport;
        bpm = (t.valid && t.tempoValid) ? mpc::clamp (t.bpm, 40.0, 300.0) : 120.0;
        const bool playing = t.valid && t.playing && t.ppqValid;
        if (playing && ! wasPlaying) lyricPos = 0;                     // phrase starts over with the song
        wasPlaying = playing;
        const double bps = bpm / 60.0 / sr;
        double ppq = playing ? t.ppqPos : freePpq;
        if (! playing) freePpq += n * bps;

        const int phraseIdx = phraseIndex();
        if (phraseIdx != lastPhrase) { lastPhrase = phraseIdx; lyricPos = 0; }
        configure();

        int pos = 0, ev = 0;
        while (pos < n)
        {
            const int blockEnd = std::min (n, pos + kControl);
            // MIDI events inside this control block
            while (ev < ctx.numMidiEvents && ctx.midi[ev].sampleOffset < blockEnd) handleMidi (ctx.midi[ev++]);
            if (getInt (kMode) == kChop) runChop (ppq + pos * bps, (blockEnd - pos) * bps, playing);
            const float dt = (float) (blockEnd - pos) / (float) sr;
            for (auto& v : voices) if (v.active) v.control (vp, (float) sr, bend, modWheel, dt);
            for (auto& v : voices) if (v.active) v.render (L + pos, R + pos, blockEnd - pos);
            clock += blockEnd - pos;
            pos = blockEnd;
        }
        while (ev < ctx.numMidiEvents) handleMidi (ctx.midi[ev++]);

        // idle long enough: the phrase starts over at the next note
        bool any = heldCount > 0; for (auto& v : voices) any = any || v.active;
        idleSamples = any ? 0 : idleSamples + n;
        if (idleSamples > sr * 2.5) lyricPos = 0;

        effects (L, R, n);
    }

    bool formatValue (int index, float plain, std::string& out) override
    {
        const int v = (int) std::lround (plain);
        if (index == kPhrase) { const int i = wrapPhrase (v - 1); out = std::to_string (v) + " " + phrases[(size_t) i].name; return true; }
        if (index == kLyric) { out = lyricText (phraseIndex()); return true; }
        if (index == kFormant) { char b[32]; std::snprintf (b, sizeof (b), "%+.1f st", plain); out = b; return true; }
        return false;
    }

    void parameterChanged (int index, float) override
    {
        if (index == kPhrase && ready) updateLyricLabel();
    }

private:
    static constexpr int kControl = 32;

    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo info;
        info.name = "HoloVox";
        info.vendor = "ECHOSCAPE";
        info.uniqueId = MPC_FOURCC ('E', 'h', 'V', 'x');
        info.version = 1000;
        info.isInstrument = true;
        info.numInputs = 0;
        info.numOutputs = 2;
        info.tailSamples = 44100 * 4;
        return info;
    }

    void program (const char* name, std::vector<float> v) { v.resize ((size_t) kNumParams, 0.0f); addProgram (name, std::move (v)); }

    // ------------------------------------------------------------------ lyrics
    void loadPhrases()
    {
        phrases = vox::builtinPhrases();
        std::vector<std::string> files;
        findText (mpc::contentPath ("Lyrics"), files);
        const std::string vstFolder = parentDir (mpc::pluginFolder());
        if (baseName (vstFolder) == "VST2 Plugins") findText (parentDir (vstFolder) + "/HoloVox/Lyrics", files);
        for (const auto& f : files)
        {
            std::FILE* fp = std::fopen (f.c_str(), "rb");
            if (! fp) continue;
            char line[512];
            while (std::fgets (line, sizeof (line), fp) && phrases.size() < kMaxPhrases)
            {
                std::string s (line);
                while (! s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) s.pop_back();
                if (s.empty() || s[0] == '#') continue;
                phrases.push_back (vox::parsePhrase (s));
            }
            std::fclose (fp);
        }
        mpc::log ("HoloVox: %d phrases (%d from lyric files)", (int) phrases.size(), (int) phrases.size() - (int) vox::builtinPhrases().size());
        ready = true;
    }

    int wrapPhrase (int i) const { const int n = (int) phrases.size(); return ((i % n) + n) % n; }
    int phraseIndex() const { return wrapPhrase (getInt (kPhrase) - 1); }

    std::string lyricText (int pi) const
    {
        std::string s;
        for (const auto& sy : phrases[(size_t) pi].syl) { if (s.size() + sy.text.size() + 1 > 31) { s += "~"; break; } s += (s.empty() ? "" : "-") + sy.text; }
        return s;
    }

    void updateLyricLabel() { set (kLyric, (float) (hashText (lyricText (phraseIndex())) % 1000)); }

    const vox::Syllable* nextSyllable (bool advance)
    {
        const auto& ph = phrases[(size_t) phraseIndex()];
        const int idx = lyricPos % (int) ph.syl.size();
        if (advance) lyricPos = (lyricPos + 1) % (int) ph.syl.size();
        return &ph.syl[(size_t) idx];
    }

    const vox::Syllable* choirSyllable()
    {
        static const int map[] = { -1, vox::kA, vox::kE, vox::kI, vox::kO, vox::kU };
        const int c = getInt (kChoirVowel);
        if (c > 0) return &vowelSyl[map[c]];
        const auto& ph = phrases[(size_t) phraseIndex()];
        return &vowelSyl[ph.syl[(size_t) (lyricPos % (int) ph.syl.size())].v1];
    }

    // ------------------------------------------------------------------ parameters -> voice / FX settings
    void configure()
    {
        const float mB = get (kMacroBreath) * 0.01f, mR = get (kMacroRobot) * 0.01f, mS = get (kMacroSpace) * 0.01f, mG = get (kMacroGlitter) * 0.01f;
        vp.character = getInt (kVoice);
        vp.formantShift = get (kFormant) + mG * 1.5f;
        vp.breath = std::clamp (get (kBreath) * 0.01f + mB * 0.55f - mR * 0.2f, 0.0f, 1.0f);
        vp.vibDepth = get (kVibrato) * (1 - mR);
        vp.vibRate = get (kVibRate);
        vp.glideMs = get (kGlide) * (1 - mR * 0.95f);
        vp.attackMs = get (kAttack); vp.releaseMs = get (kRelease);
        vp.consonants = get (kConsonants) * 0.01f;
        vp.buzz = mR * 0.6f;
        vp.humanize = 1 - mR;
        vp.bright = mG * 0.8f + mB * 0.3f;

        fx.drive = get (kDrive) * 0.01f;
        fx.crush = std::clamp (get (kCrush) * 0.01f + mR * 0.35f, 0.0f, 1.0f);
        fx.chorus = std::clamp (get (kChorus) * 0.01f + mG * 0.5f, 0.0f, 1.0f);
        fx.delay = std::clamp (get (kDelayMix) * 0.01f + mS * 0.35f, 0.0f, 1.0f);
        fx.reverb = std::clamp (get (kReverbMix) * 0.01f + mS * 0.45f + mB * 0.12f, 0.0f, 1.0f);
        fx.size = std::clamp (get (kReverbSize) * 0.01f + mS * 0.3f, 0.0f, 1.0f);
        glitterOctave = mG;

        // effect objects (block rate)
        drive.set (0, 0, 0, fx.drive, fx.drive, 0.75, 0, fx.drive > 0.001 ? 1.0 : 0.0, 1000);
        crushBits = 16.0f - 12.0f * fx.crush;
        crushQ = std::pow (2.0f, crushBits - 1);
        crushStep = std::max (1.0f, 1.0f + fx.crush * 7.0f);
        const int ft = getInt (kFilterType);
        filterType = ft;
        if (ft) { const double q = 0.6 + get (kReso) * 0.08; fL.set (get (kCutoff), q, sr); fR.set (get (kCutoff), q, sr); }
        chorus.set (0.012, 0.55, 0.006, 0.1, fx.chorus * 0.6, 0.5, 1.0, 0, 2);
        static const double beats[] = { 0.25, 0.5, 0.75, 1.0, 1.5, 2.0 };
        const double secs = beats[mpc::clamp (getInt (kDelayTime), 0, 5)] * 60.0 / bpm;
        delay.set (secs, std::min (4.0, secs * 1.5), get (kDelayFb), get (kDelayFb) * 0.9, fx.delay * 100, fx.delay * 100);
        reverb.set (0.5 + fx.size * fx.size * 30.0, fx.reverb, 0.35, 0.65, 1.0, 0.015);
    }

    // ------------------------------------------------------------------ notes
    void handleMidi (const mpc::MidiEvent& e)
    {
        if (e.isNoteOn()) noteOn (e.data[1], e.data[2] / 127.0f);
        else if (e.isNoteOff()) noteOff (e.data[1]);
        else if (e.isPitchBend()) bend = (float) (((e.data[2] << 7) | e.data[1]) - 8192) / 8192.0f * 2.0f;
        else if (e.isController())
        {
            if (e.data[1] == 1) modWheel = e.data[2] / 127.0f;
            if (e.data[1] == 123 || e.data[1] == 120) { for (auto& v : voices) v.release(); held.clear(); heldCount = 0; }
        }
    }

    void noteOn (int note, float vel)
    {
        idleSamples = 0;
        if (heldCount < 16) { held.push (note); ++heldCount; }
        const int mode = getInt (kMode);
        if (mode == kChop) return;                                    // the chop sequencer plays held notes
        if (mode == kSingMono)
        {
            const bool legato = anyGated();
            const auto* syl = nextSyllable (true);
            if (legato) { for (auto& v : voices) if (v.active && v.gate) { v.start (syl, note, (float) note + groupOffset (v), vel, voiceDetune (v), voiceFormant (v), v.gain, 0, true, rnd()); } return; }
            for (auto& v : voices) if (v.active) v.release();
            spawn (syl, note, vel, ++groupId);
            return;
        }
        if (mode == kSingPoly)
        {
            const bool chord = clock - lastOnSample < (int64_t) (0.03 * sr);   // notes within 30 ms share a syllable
            lastOnSample = clock;
            const auto* syl = (chord && lastSyl) ? lastSyl : nextSyllable (true);
            lastSyl = syl;
            spawn (syl, note, vel, ++groupId);
            return;
        }
        spawn (choirSyllable(), note, vel, ++groupId);               // choir
    }

    void noteOff (int note)
    {
        held.remove (note); heldCount = held.count;
        const int mode = getInt (kMode);
        if (mode == kChop) return;
        if (mode == kSingMono)
        {
            bool ours = false; for (auto& v : voices) ours = ours || (v.active && v.gate && v.key == note);
            if (! ours) return;
            if (heldCount > 0)                                         // fall back to the previous key, same syllable
            {
                const int back = held.last();
                for (auto& v : voices) if (v.active && v.gate) { v.key = back; v.setTarget ((float) back + groupOffset (v)); }
                return;
            }
        }
        for (auto& v : voices) if (v.active && v.gate && v.key == note) v.release();
    }

    bool anyGated() const { for (auto& v : voices) if (v.active && v.gate) return true; return false; }

    // unison layout: detune and formant spread per sub-voice, plus the Glitter octave doubler
    void spawn (const vox::Syllable* syl, int note, float vel, int group, float gateSamples = 0, float pitchOffset = 0)
    {
        const int uni = mpc::clamp (getInt (kUnison), 1, 4) + (getInt (kMode) == kChoir ? 1 : 0);
        const float det = get (kDetune);
        static const float spread[5][5] = { { 0 }, { -0.5f, 0.5f }, { -1, 0, 1 }, { -1, -0.33f, 0.33f, 1 }, { -1, -0.5f, 0, 0.5f, 1 } };
        const int count = std::min (uni, 5);
        const float g = 1.0f / std::sqrt ((float) count);
        for (int i = 0; i < count; ++i)
        {
            vox::Voice& v = grab();
            const float sp = spread[count - 1][i];
            v.group = group;
            v.start (syl, note, (float) note + pitchOffset, vel, sp * det, 1.0f + sp * 0.03f, g, count > 1 ? sp * 0.7f : 0.0f, false, rnd());
            v.extra = pitchOffset;
            if (gateSamples > 0) v.autoRelease (gateSamples);
        }
        if (glitterOctave > 0.15f)
        {
            vox::Voice& v = grab();
            v.group = group;
            v.start (syl, note, (float) note + pitchOffset + 12, vel, 6, 1.06f, glitterOctave * 0.45f, 0.3f, false, rnd());
            v.extra = pitchOffset + 12;
            if (gateSamples > 0) v.autoRelease (gateSamples);
        }
    }

    float groupOffset (const vox::Voice& v) const { return v.extra; }
    float voiceDetune (const vox::Voice&) const { return 0; }
    float voiceFormant (const vox::Voice&) const { return 1; }

    vox::Voice& grab()
    {
        for (auto& v : voices) if (! v.active) return v;
        vox::Voice* q = &voices[0];
        for (auto& v : voices) { const float a = v.level() * (v.inRelease() ? 0.3f : 1.0f), b = q->level() * (q->inRelease() ? 0.3f : 1.0f); if (a < b) q = &v; }
        return *q;
    }

    uint32_t rnd() { seed = seed * 1664525u + 1013904223u; return seed; }

    // ------------------------------------------------------------------ chop sequencer
    void runChop (double ppq, double spanBeats, bool)
    {
        static const double rates[] = { 0.5, 0.25, 1.0 / 6.0, 0.125 };
        const double stepBeats = rates[mpc::clamp (getInt (kChopRate), 0, 3)];
        const long s0 = (long) std::floor (ppq / stepBeats), s1 = (long) std::floor ((ppq + spanBeats) / stepBeats);
        if (s1 == s0 && chopStep >= 0) return;
        for (long s = (chopStep < 0 ? s1 : s0 + 1); s <= s1; ++s)
        {
            chopStep = s;
            if (heldCount == 0) continue;
            const char* pat = kChopPatterns[mpc::clamp (getInt (kChopPattern), 0, kNumPatterns - 1)];
            const int idx = (int) (((s % 16) + 16) % 16);
            if (pat[idx] != 'x') continue;
            float off = 0;
            switch (getInt (kChopPitch))
            {
                case 1: off = (idx % 4 == 2) ? 12.0f : 0.0f; break;
                case 2: { static const float j[8] = { 0, 0, 12, 0, 0, 12, 24, 12 }; off = j[idx % 8]; break; }
                case 3: { static const float f[4] = { 0, 7, 12, 7 }; off = f[idx % 4]; break; }
                case 4: { const uint32_t h = (uint32_t) (s * 2654435761u) >> 16; static const float r[4] = { -12, 0, 7, 12 }; off = r[h % 4]; break; }
                default: break;
            }
            const auto* syl = nextSyllable (true);
            const float gate = (float) (stepBeats * 60.0 / bpm * sr * get (kChopGate) * 0.01);
            ++groupId;
            for (int k = 0; k < held.count; ++k) spawn (syl, held.notes[k], 0.9f, groupId, gate, off);
        }
    }

    // ------------------------------------------------------------------ FX
    void effects (float* L, float* R, int n)
    {
        const float outGain = std::pow (10.0f, get (kOutput) / 20.0f);
        for (int i = 0; i < n; ++i)
        {
            float l = L[i] * 0.7f, r = R[i] * 0.7f;
            if (fx.drive > 0.001f) drive.process (l, r);
            if (fx.crush > 0.001f)
            {
                if (++crushCount >= crushStep) { crushCount = 0; heldL = l; heldR = r; }
                l = std::round (heldL * crushQ) / crushQ; r = std::round (heldR * crushQ) / crushQ;
            }
            if (filterType) { double lp, bp, hp; fL.tick (l, lp, bp, hp); l = (float) (filterType == 1 ? lp : filterType == 2 ? hp : bp);
                              fR.tick (r, lp, bp, hp); r = (float) (filterType == 1 ? lp : filterType == 2 ? hp : bp); }
            if (fx.chorus > 0.001f) chorus.process (l, r);
            delay.process (l, r);
            reverb.process (l, r);
            l *= outGain; r *= outGain;
            limiter.process (l, r);
            L[i] = std::isfinite (l) ? l : 0.0f; R[i] = std::isfinite (r) ? r : 0.0f;
        }
    }

    // ------------------------------------------------------------------ state
    struct Held
    {
        int notes[16]; int count = 0;
        void clear() { count = 0; }
        void push (int n) { remove (n); if (count < 16) notes[count++] = n; }
        void remove (int n) { for (int i = 0; i < count; ++i) if (notes[i] == n) { for (int k = i; k < count - 1; ++k) notes[k] = notes[k + 1]; --count; return; } }
        int last() const { return count ? notes[count - 1] : -1; }
    } held;
    int heldCount = 0, monoStack = 0;

    struct Fx { float drive = 0, crush = 0, chorus = 0, delay = 0, reverb = 0, size = 0.5f; } fx;
    double sr = 44100, bpm = 120, freePpq = 0;
    bool wasPlaying = false, ready = false;
    int lastPhrase = -1, lyricPos = 0, groupId = 0, filterType = 0;
    long chopStep = -1;
    int64_t clock = 0, lastOnSample = -1000000;
    double idleSamples = 0;
    float bend = 0, modWheel = 0, glitterOctave = 0, crushBits = 16, crushQ = 32768, crushStep = 1, heldL = 0, heldR = 0;
    int crushCount = 0;
    uint32_t seed = 0x1234567u;
    const vox::Syllable* lastSyl = nullptr;

    std::vector<vox::Phrase> phrases;
    vox::Syllable vowelSyl[vox::kNumVowels];
    vox::VoiceParams vp;
    vox::Voice voices[kVoices];

    sp::dsp::Distortion drive;
    sp::dsp::ModDelay chorus;
    sp::dsp::StereoDelay delay;
    sp::dsp::Reverb reverb;
    sp::dsp::Limiter limiter;
    sp::dsp::Svf fL, fR;
};

MPC_PLUGIN_ENTRY (HoloVox)
