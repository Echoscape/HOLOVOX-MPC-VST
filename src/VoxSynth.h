// VoxSynth.h - HoloVox's singing voice: a glottal pulse source + aspiration noise through five
// parallel formant resonators, plus a frication noise band for consonants. Each voice sings one
// syllable: onset consonants -> held vowel (with diphthong glide) -> coda consonants -> release.
// Pitch moves on a slightly springy glide (the "vocal synth" overshoot) with delayed vibrato.
//
// Realtime-safe: fixed voice pool, no allocation; coefficients update every 32 samples with a
// polynomial tan, so there are no per-sample transcendental calls.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include "Phonemes.h"

namespace vox
{
constexpr double kPi = 3.14159265358979323846;

inline float fastSin01 (double phase)            // sin(2*pi*phase)
{
    double q = phase - std::floor (phase);
    float sign = 1.0f;
    if (q >= 0.5) { q -= 0.5; sign = -1.0f; }
    const float x = (float) (q * 2.0);
    float y = 4.0f * x * (1.0f - x);
    y += 0.225f * (y * y - y);
    return sign * y;
}

// state-variable band-pass, peak gain normalised to 1
struct Bp
{
    float ic1 = 0, ic2 = 0, a1 = 0, a2 = 0, a3 = 0, k = 1;
    void set (float fc, float q, float sr)
    {
        const float x = (float) kPi * std::min (fc, sr * 0.42f) / sr;
        const float x2 = x * x;
        const float g = x * (1.0f + x2 * (1.0f / 3.0f + x2 * (2.0f / 15.0f + x2 * (17.0f / 315.0f))));   // tan(x)
        k = 1.0f / std::max (0.3f, q);
        a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    float tick (float x)
    {
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2;
        return v1 * k;
    }
    void reset() { ic1 = ic2 = 0; }
};

struct Character { const char* name; float fScale, tiltHz, buzz, breath, jitter, vibMul; };
inline const Character& character (int i)
{
    static const Character c[] = {
        { "Angel", 1.10f, 2600, 0.10f, 0.16f, 0.6f, 1.0f },
        { "Pop", 1.00f, 2200, 0.18f, 0.05f, 0.5f, 1.0f },
        { "Kid", 1.22f, 2800, 0.12f, 0.08f, 0.7f, 1.1f },
        { "Boy", 0.86f, 1600, 0.20f, 0.04f, 0.5f, 0.9f },
        { "Deep", 0.76f, 1200, 0.25f, 0.03f, 0.4f, 0.8f },
        { "Robo", 1.00f, 3500, 0.85f, 0.00f, 0.0f, 0.0f },
    };
    return c[std::clamp (i, 0, 5)];
}
constexpr int kNumCharacters = 6;

struct VoiceParams
{
    float formantShift = 0;      // semitones
    float breath = 0.1f;         // 0..1
    float vibDepth = 30;         // cents
    float vibRate = 5.5f;        // Hz
    float glideMs = 60;
    float attackMs = 8, releaseMs = 180;
    float consonants = 1;        // 0..1
    float buzz = 0;              // extra source buzz (Robot macro)
    float humanize = 1;          // pitch drift amount (Robot macro turns it off)
    float bright = 0;            // tilt opener (Glitter macro)
    int character = 1;
};

class Voice
{
public:
    bool active = false, gate = false;
    int key = -1;                 // MIDI note that owns it (for note-off)
    int group = 0;                // unison group id
    float extra = 0;              // pitch offset of this sub-voice (octave doubler, chop pitch)
    float vel = 1, gain = 1, panL = 0.707f, panR = 0.707f;

    void start (const Syllable* s, int note, float pitchSemis, float velocity, float detuneCents, float formantMul, float g, float pan, bool legatoFrom, uint32_t seed)
    {
        syl = s; key = note; vel = velocity; gain = g; detune = detuneCents; fMul = formantMul;
        panL = std::sqrt (0.5f * (1 - pan)); panR = std::sqrt (0.5f * (1 + pan));
        target = pitchSemis;
        if (! legatoFrom || ! active) { pos = pitchSemis; velo = 0; env = 0; cur = s && ! s->onset.empty() ? s->onset[0].t : vowelTarget (s ? s->v1 : kA);
            for (auto& f : form) f.reset(); fric.reset(); tiltZ = 0; phase = 0; vibT = 0; }
        else vibT = std::min (vibT, 0.12f);           // legato: vibrato restarts gently
        stage = 0; seg = 0; segT = 0; nucT = 0;
        active = true; gate = true; rng = seed | 1u;
        if (! s || s->onset.empty()) { stage = 1; goal = vowelTarget (s ? s->v1 : kA); trans = 30; }
        releasing = false; gateLeft = 0;
    }

    void release() { gate = false; }
    void autoRelease (float samples) { gateLeft = samples; }            // chop steps: let go after this long
    void setTarget (float semis) { target = semis; }

    // control-rate update; dt in seconds
    void control (const VoiceParams& p, float sr, float bendSemis, float modWheel, float dt)
    {
        const Character& ch = character (p.character);
        // --- articulation timeline
        const float cons = p.consonants;
        auto segMs = [&] (const Seg& s) { return s.ms * (0.4f + 0.6f * cons); };
        if (stage == 0)
        {
            if (cons <= 0.01f || seg >= (int) syl->onset.size()) { stage = 1; goal = vowelTarget (syl->v1); trans = 35; }
            else
            {
                const Seg& s = syl->onset[(size_t) seg]; goal = s.t; trans = s.trans;
                segT += dt * 1000;
                if (segT >= segMs (s)) { ++seg; segT = 0; }
            }
        }
        if (stage == 1)
        {
            nucT += dt;
            if (syl->v2 >= 0 && nucT > 0.14f) { goal = vowelTarget (syl->v2); trans = 90; }
            else { goal = vowelTarget (syl->v1); if (nucT > 0.08f) trans = 35; }
            if (! gate && nucT > 0.05f) { stage = 2; seg = 0; segT = 0; }     // short notes still show their vowel
        }
        if (stage == 2)
        {
            if (cons <= 0.01f || seg >= (int) syl->coda.size()) { stage = 3; releasing = true; }
            else
            {
                const Seg& s = syl->coda[(size_t) seg]; goal = s.t; trans = s.trans;
                segT += dt * 1000;
                if (segT >= segMs (s)) { ++seg; segT = 0; }
            }
        }

        // --- smoothing toward the articulation goal
        const float a = 1.0f - std::exp (-dt * 1000.0f / std::max (2.0f, trans));
        for (int k = 0; k < 5; ++k) { cur.f[k] += (goal.f[k] - cur.f[k]) * a; cur.g[k] += (goal.g[k] - cur.g[k]) * a; }
        cur.voice += (goal.voice - cur.voice) * a;
        cur.asp += (goal.asp - cur.asp) * a;
        const float af = 1.0f - std::exp (-dt * 1000.0f / 6.0f);      // frication moves fast
        cur.fric += (goal.fric - cur.fric) * af;
        cur.fricHz += (goal.fricHz - cur.fricHz) * af;
        cur.fricQ += (goal.fricQ - cur.fricQ) * af;

        // --- pitch: springy glide with a little overshoot, delayed vibrato, slow drift
        if (p.glideMs <= 1) { pos = target; velo = 0; }
        else
        {
            const float w = 4.6f / (p.glideMs * 0.001f), z = 0.62f;
            const int sub = 4; const float h = dt / sub;
            for (int i = 0; i < sub; ++i) { const float acc = w * w * (target - pos) - 2 * z * w * velo; velo += acc * h; pos += velo * h; }
        }
        vibT += dt;
        const float ramp = std::clamp ((vibT - 0.18f) / 0.35f, 0.0f, 1.0f);
        vibPh += p.vibRate * dt; if (vibPh >= 1) vibPh -= 1;
        const float vib = (p.vibDepth * ch.vibMul * ramp + modWheel * 60) * 0.01f * fastSin01 (vibPh);
        driftPh += 0.37f * dt; if (driftPh >= 1) driftPh -= 1;
        const float drift = p.humanize * ch.jitter * 0.06f * (fastSin01 (driftPh) + 0.5f * fastSin01 (driftPh * 2.3));
        const float semis = pos + bendSemis + vib + drift + detune * 0.01f;
        inc = 440.0 * std::pow (2.0, (semis - 69) / 12.0) / sr;
        const float f0 = (float) (inc * sr);

        // --- filters
        const float fs = ch.fScale * std::pow (2.0f, p.formantShift / 12.0f) * fMul;
        static const float bw[5] = { 90, 110, 160, 220, 280 };
        for (int k = 0; k < 5; ++k)
        {
            float f = cur.f[k] * (k < 3 ? fs : std::sqrt (fs));
            if (k == 0) f = std::max (f, f0 * 1.08f);                 // sopranos: F1 rides above the pitch
            if (k == 1) f = std::max (f, cur.f[0] * fs + 150);
            form[(size_t) k].set (f, f / (bw[k] * std::sqrt (fs)), sr);
        }
        fric.set (cur.fricHz, cur.fricQ, sr);
        tiltA = 1.0f - std::exp (-2.0f * (float) kPi * std::min (6000.0f, ch.tiltHz * (1 + 2 * p.bright)) / sr);
        buzz = std::clamp (ch.buzz + p.buzz, 0.0f, 1.0f);
        breath = std::clamp (ch.breath + p.breath, 0.0f, 1.0f);
        attackStep = 1.0f / std::max (1.0f, p.attackMs * 0.001f * sr);
        releaseMul = std::exp (-6.9f / std::max (1.0f, p.releaseMs * 0.001f * sr));
    }

    // add this voice into L/R
    void render (float* L, float* R, int n)
    {
        if (gateLeft > 0) { gateLeft -= (float) n; if (gateLeft <= 0) { gateLeft = 0; gate = false; } }
        for (int i = 0; i < n; ++i)
        {
            if (! releasing) env = std::min (1.0f, env + attackStep);
            else { env *= releaseMul; if (env < 1e-4f) { active = false; return; } }
            phase += inc; if (phase >= 1) phase -= 1;
            // glottal source: band-limited saw, tilted toward a soft pulse; "buzz" opens it up
            float saw = (float) (2 * phase - 1);
            if (phase < inc) { const float t = (float) (phase / inc); saw -= t + t - t * t - 1; }
            else if (phase > 1 - inc) { const float t = (float) ((phase - 1) / inc); saw -= t * t + t + t + 1; }
            tiltZ += tiltA * (saw - tiltZ);
            const float src = tiltZ * 2.2f * (1 - buzz) + saw * 0.55f * buzz;
            const float nz = noise();
            const float puff = phase < 0.45 ? 1.0f : 0.35f;              // breath pulses with the glottis
            const float asp = nz * (cur.asp + breath * cur.voice * 0.32f * puff);
            const float x = src * cur.voice + asp;
            float y = 0;
            // parallel formants with alternating polarity (Klatt) so neighbours don't cancel between them
            y = cur.g[0] * form[0].tick (x) - cur.g[1] * form[1].tick (x) + cur.g[2] * form[2].tick (x)
              - cur.g[3] * form[3].tick (x) + cur.g[4] * form[4].tick (x);
            const float fr = fric.tick (nz) * cur.fric * 0.6f;
            const float s = (y * 0.9f + fr) * env * vel * gain;
            L[i] += s * panL; R[i] += s * panR;
        }
    }

    float level() const { return active ? env : 0; }
    bool inRelease() const { return releasing; }

private:
    float noise() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return (float) (int32_t) rng * (1.0f / 2147483648.0f); }

    const Syllable* syl = nullptr;
    int stage = 0, seg = 0;
    float segT = 0, nucT = 0, trans = 30;
    Target cur, goal;
    float pos = 60, target = 60, velo = 0, detune = 0, fMul = 1;
    float vibT = 0, vibPh = 0, driftPh = 0;
    double phase = 0, inc = 0.005;
    float env = 0, attackStep = 0.01f, releaseMul = 0.999f, tiltZ = 0, tiltA = 0.1f, buzz = 0, breath = 0;
    bool releasing = false;
    float gateLeft = 0;
    Bp form[5], fric;
    uint32_t rng = 1;
};
} // namespace vox
