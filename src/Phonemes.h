// Phonemes.h - turns lyric text into sung syllables for HoloVox's formant voice.
//
// A syllable is: onset consonants (played at note-on) + a vowel nucleus (held while the note
// is held, optionally gliding to a second vowel for diphthongs) + coda consonants (played at
// note-off). Text is split into syllables with simple English / romaji spelling rules, so
// "for-ev-er", "forever", "ki ra ki ra" and "baby" all work. Hyphens and spaces force breaks.
//
// Load-time only (allocates). Never call from process().
#pragma once

#include <algorithm>
#include <cctype>
#include <cstring>
#include <string>
#include <vector>

namespace vox
{
// ---------------------------------------------------------------- articulation targets
struct Target
{
    float f[5] { 850, 1220, 2810, 3800, 4950 };   // formant frequencies (female reference)
    float g[5] { 1, 0.7f, 0.35f, 0.18f, 0.1f };   // formant gains
    float voice = 1;                              // glottal source level
    float asp = 0;                                // aspiration noise through the formants ("h")
    float fric = 0, fricHz = 5000, fricQ = 1;     // frication noise (own band-pass)
};

enum Vowel { kA = 0, kE, kI, kIh, kO, kU, kSchwa, kNumVowels };

inline const Target& vowelTarget (int v)
{
    static Target t[kNumVowels];
    static bool init = false;
    if (! init)
    {
        const float F[kNumVowels][3] = { {850,1220,2810}, {610,2330,2990}, {310,2790,3310}, {430,2480,3070}, {590,920,2710}, {370,950,2670}, {700,1400,2780} };
        const float G[kNumVowels][5] = { {1,.80f,.45f,.25f,.14f}, {1,.75f,.55f,.28f,.14f}, {1,.70f,.60f,.30f,.15f}, {1,.70f,.50f,.28f,.14f},
                                         {1,.80f,.35f,.18f,.08f}, {1,.55f,.22f,.12f,.06f}, {1,.75f,.40f,.22f,.10f} };
        for (int i = 0; i < kNumVowels; ++i)
        {
            for (int k = 0; k < 3; ++k) t[i].f[k] = F[i][k];
            t[i].f[3] = 3850; t[i].f[4] = 4950;
            for (int k = 0; k < 5; ++k) t[i].g[k] = G[i][k];
        }
        init = true;
    }
    return t[std::clamp (v, 0, kNumVowels - 1)];
}

inline const char* vowelName (int v) { static const char* n[] = { "a", "e", "i", "ih", "o", "u", "uh" }; return n[std::clamp (v, 0, kNumVowels - 1)]; }

struct Seg { Target t; float ms = 60; float trans = 25; };   // one articulation step

struct Syllable
{
    std::vector<Seg> onset, coda;
    int v1 = kA, v2 = -1;          // nucleus vowel (+ diphthong target)
    std::string text;              // as written, for the display
};

struct Phrase { std::string name; std::vector<Syllable> syl; };

// ---------------------------------------------------------------- consonants
namespace detail
{
inline Target voiced (std::initializer_list<float> f, std::initializer_list<float> g, float voice)
{
    Target t; int i = 0; for (float x : f) t.f[i++] = x; i = 0; for (float x : g) t.g[i++] = x; t.voice = voice; return t;
}
inline Target noise (const Target& vowel, float voice, float fric, float hz, float q, float asp = 0)
{
    Target t = vowel; t.voice = voice; t.fric = fric; t.fricHz = hz; t.fricQ = q; t.asp = asp; return t;
}

// Appends the segments for one consonant. `next` is the vowel it leads into (for transitions).
inline void consonant (const std::string& c, const Target& next, std::vector<Seg>& out, bool coda)
{
    auto add = [&] (const Target& t, float ms, float trans = 20) { out.push_back ({ t, ms, trans }); };
    Target closure = next; closure.voice = 0; closure.g[0] *= 0.2f;
    Target vbar = next; vbar.voice = 0.18f; for (int k = 1; k < 5; ++k) vbar.g[k] *= 0.1f;
    auto plosive = [&] (bool voicedP, float hz, float q) {
        add (voicedP ? vbar : closure, coda ? 30 : 38, 8);
        add (noise (next, voicedP ? 0.25f : 0, 1.0f, hz, q), 9, 2);
        if (! voicedP) add (noise (next, 0, 0.15f, hz, q, 0.6f), 26, 10);
    };
    if (c == "m") add (voiced ({ 280, 1100, 2500, 3500, 4500 }, { 0.9f, 0.15f, 0.08f, 0.04f, 0.02f }, 0.65f), 75, 25);
    else if (c == "n") add (voiced ({ 280, 1700, 2600, 3500, 4500 }, { 0.9f, 0.2f, 0.1f, 0.04f, 0.02f }, 0.65f), 65, 25);
    else if (c == "ng") add (voiced ({ 280, 2200, 2900, 3500, 4500 }, { 0.9f, 0.15f, 0.08f, 0.04f, 0.02f }, 0.6f), 70, 25);
    else if (c == "l") add (voiced ({ 380, 1250, 2800, 3600, 4800 }, { 1, 0.5f, 0.25f, 0.1f, 0.05f }, 0.85f), 55, 30);
    else if (c == "r") add (voiced ({ 420, 1250, 1650, 3200, 4500 }, { 1, 0.6f, 0.5f, 0.15f, 0.05f }, 0.85f), 60, 35);
    else if (c == "w") { Target t = vowelTarget (kU); t.voice = 0.75f; add (t, 45, 35); }
    else if (c == "y") { Target t = vowelTarget (kI); t.voice = 0.75f; add (t, 40, 35); }
    else if (c == "s") add (noise (next, 0, 1.0f, 6500, 2.2f), 95, 15);
    else if (c == "z") add (noise (next, 0.4f, 0.7f, 6000, 2.0f), 75, 15);
    else if (c == "sh") add (noise (next, 0, 1.0f, 3000, 1.6f), 90, 15);
    else if (c == "zh") add (noise (next, 0.4f, 0.7f, 2900, 1.5f), 70, 15);
    else if (c == "f") add (noise (next, 0, 0.45f, 5200, 0.6f), 75, 15);
    else if (c == "v") add (noise (next, 0.45f, 0.35f, 4800, 0.6f), 65, 15);
    else if (c == "th") add (noise (next, 0, 0.35f, 6200, 0.5f), 70, 15);
    else if (c == "h") add (noise (next, 0, 0, 1000, 1, 0.9f), 60, 25);
    else if (c == "p") plosive (false, 900, 0.8f);
    else if (c == "b") plosive (true, 900, 0.8f);
    else if (c == "t") plosive (false, 4500, 1.2f);
    else if (c == "d") plosive (true, 4200, 1.2f);
    else if (c == "k") plosive (false, 1900, 1.5f);
    else if (c == "g") plosive (true, 1800, 1.5f);
    else if (c == "ch") { add (closure, 35, 8); add (noise (next, 0, 1.0f, 3000, 1.6f), 70, 8); }
    else if (c == "j") { add (vbar, 30, 8); add (noise (next, 0.4f, 0.75f, 2900, 1.5f), 60, 8); }
}

inline bool isV (char c) { return c == 'a' || c == 'e' || c == 'i' || c == 'o' || c == 'u' || c == 'y'; }

// one vowel letter group -> nucleus (v1, v2). closed = followed by a consonant in the same syllable.
inline void nucleus (const std::string& g, bool closed, int& v1, int& v2)
{
    v2 = -1;
    if (g == "ai" || g == "ay" || g == "ei" || g == "ey" || g == "eigh") { v1 = kE; v2 = kI; }
    else if (g == "ie" || g == "igh") { v1 = kA; v2 = kI; }
    else if (g == "ee" || g == "ea" || g == "y" || g == "ey") v1 = kI;
    else if (g == "oo" || g == "ou" || g == "ew" || g == "ue" || g == "you") v1 = kU;
    else if (g == "ow" || g == "au" || g == "aw") { v1 = kA; v2 = kU; }
    else if (g == "oi" || g == "oy") { v1 = kO; v2 = kI; }
    else if (g == "oa" || g == "oe" || g == "o") { v1 = kO; if (! closed) v2 = -1; }
    else if (g == "a") v1 = kA;
    else if (g == "e") v1 = closed ? kE : kE;
    else if (g == "i") v1 = closed ? kIh : kI;
    else if (g == "u") v1 = closed ? kSchwa : kU;
    else if (! g.empty()) nucleus (g.substr (0, 1), closed, v1, v2);
    else v1 = kSchwa;
}

// letters -> consonant phone names, handling digraphs
inline std::vector<std::string> consonants (const std::string& s, char nextVowel)
{
    std::vector<std::string> out;
    for (size_t i = 0; i < s.size(); ++i)
    {
        const std::string two = s.substr (i, 2);
        if (two == "sh" || two == "ch" || two == "th" || two == "ng" || two == "zh") { out.push_back (two); ++i; continue; }
        if (two == "ph") { out.push_back ("f"); ++i; continue; }
        if (two == "wh") { out.push_back ("w"); ++i; continue; }
        if (two == "ck") { out.push_back ("k"); ++i; continue; }
        if (two == "qu") { out.push_back ("k"); out.push_back ("w"); ++i; continue; }
        const char c = s[i];
        if (i + 1 < s.size() && s[i + 1] == c) continue;            // doubled letters
        switch (c)
        {
            case 'c': out.push_back ((i + 1 == s.size() && (nextVowel == 'e' || nextVowel == 'i' || nextVowel == 'y')) ? "s" : "k"); break;
            case 'q': out.push_back ("k"); break;
            case 'x': out.push_back ("k"); out.push_back ("s"); break;
            case 'j': out.push_back ("j"); break;
            case 'b': case 'd': case 'f': case 'g': case 'h': case 'k': case 'l': case 'm': case 'n':
            case 'p': case 'r': case 's': case 't': case 'v': case 'w': case 'y': case 'z':
                out.push_back (std::string (1, c)); break;
            default: break;
        }
    }
    return out;
}

// split one word into syllables
inline void word (std::string w, std::vector<Syllable>& out)
{
    std::string clean;
    for (char c : w) if (std::isalpha ((unsigned char) c)) clean += (char) std::tolower ((unsigned char) c);
    if (clean.empty()) return;
    auto replaceAll = [&] (const char* a, const char* b) { size_t at; while ((at = clean.find (a)) != std::string::npos) clean.replace (at, std::strlen (a), b); };
    replaceAll ("eigh", "ei"); replaceAll ("igh", "ie"); replaceAll ("augh", "aw"); replaceAll ("ough", "o");
    const std::string whole = clean;
    // silent final e ("time", "close") when there's another vowel before it: it makes the vowel long
    bool longVowel = false;
    if (clean.size() > 2 && clean.back() == 'e' && ! isV (clean[clean.size() - 2]))
    {
        bool other = false; for (size_t i = 0; i + 2 < clean.size(); ++i) other = other || isV (clean[i]);
        if (other) { clean.pop_back(); longVowel = true; }
    }
    // tokens: alternating consonant groups and vowel groups ('y' is a consonant at the start of a group)
    struct Tok { std::string s; bool vowel; };
    std::vector<Tok> toks;
    for (size_t i = 0; i < clean.size(); ++i)
    {
        const char c = clean[i];
        bool v = isV (c);
        if (c == 'y') v = ! (i == 0 || (i + 1 < clean.size() && isV (clean[i + 1]) && clean[i + 1] != 'y'));   // "yeah", "maya": y is a consonant
        if (toks.empty() || toks.back().vowel != v) toks.push_back ({ std::string (1, c), v });
        else toks.back().s += c;
    }
    if (toks.size() == 1 && ! toks[0].vowel) { toks.push_back ({ "", true }); }        // "hm", "mm": hum on a schwa
    // assign consonant groups: one consonant goes to the next syllable, two or more split
    struct Raw { std::string on, vow, co; };
    std::vector<Raw> raws;
    std::string pending;
    for (size_t i = 0; i < toks.size(); ++i)
    {
        if (! toks[i].vowel) { pending = toks[i].s; continue; }
        Raw r; r.vow = toks[i].s;
        if (raws.empty()) r.on = pending;
        else
        {
            const std::string& c = pending;
            const bool digraph = c.size() == 2 && (c == "sh" || c == "ch" || c == "th" || c == "ph" || c == "wh" || c == "ck");
            if (c.size() <= 1 || digraph) r.on = c;
            else { raws.back().co += c.substr (0, 1); r.on = c.substr (1); }
        }
        pending.clear();
        raws.push_back (r);
    }
    if (! raws.empty()) raws.back().co += pending;
    for (size_t ri = 0; ri < raws.size(); ++ri)
    {
        auto& r = raws[ri];
        Syllable s;
        nucleus (r.vow, ! r.co.empty(), s.v1, s.v2);
        const bool last = ri + 1 == raws.size();
        if (last && longVowel && r.vow.size() == 1)                  // "time" -> t-ai-m, "made" -> m-ei-d
        {
            switch (r.vow[0]) { case 'a': s.v1 = kE; s.v2 = kI; break; case 'i': case 'y': s.v1 = kA; s.v2 = kI; break;
                                case 'o': s.v1 = kO; s.v2 = -1; break; case 'u': s.v1 = kU; break; case 'e': s.v1 = kI; break; default: break; }
            if (whole == "love" || whole == "come" || whole == "some" || whole == "done" || whole == "one") { s.v1 = kSchwa; s.v2 = -1; }
        }
        if (raws.size() == 1 && r.co.empty() && r.vow == "e") s.v1 = (whole == "the") ? kSchwa : kI;   // me, we, she, be / the
        if (whole == "yeah" || whole == "yea") { s.v1 = kE; s.v2 = kA; r.co.clear(); }
        const Target& nv = vowelTarget (s.v1);
        const Target& endV = vowelTarget (s.v2 >= 0 ? s.v2 : s.v1);
        for (auto& c : consonants (r.on, r.vow.empty() ? 'a' : r.vow[0])) consonant (c, nv, s.onset, false);
        for (auto& c : consonants (r.co, 'x')) consonant (c, endV, s.coda, true);
        s.text = r.on + r.vow + r.co;
        out.push_back (std::move (s));
    }
}
} // namespace detail

inline Phrase parsePhrase (const std::string& line, const std::string& name = {})
{
    Phrase p;
    p.name = name;
    if (p.name.empty()) { p.name = line; if (p.name.size() > 31) p.name = p.name.substr (0, 30) + "~"; }
    std::string cur;
    auto flush = [&] { if (! cur.empty()) detail::word (cur, p.syl); cur.clear(); };
    for (char c : line)
    {
        if (c == ' ' || c == '-' || c == '\t' || c == ',' || c == '.' || c == '/' || c == '|' || c == '!' || c == '?') flush();
        else cur += c;
    }
    flush();
    if (p.syl.empty()) { Syllable s; s.v1 = kA; s.text = "ah"; p.syl.push_back (s); }
    return p;
}

// Built-in phrases: vocal-chop staples, solfege and romaji syllables (all generic, no song lyrics).
inline std::vector<Phrase> builtinPhrases()
{
    static const char* lines[][2] = {
        { "ooh", "Ooh" }, { "aah", "Aah" }, { "oh", "Oh" }, { "ee", "Ee" }, { "mm", "Mm (hum)" },
        { "la la la la", "La la la" }, { "na na na na", "Na na na" }, { "da da da da", "Da da da" }, { "doo doo doo doo", "Doo doo" },
        { "ba ba ba ba", "Ba ba ba" }, { "yeah yeah yeah", "Yeah yeah" }, { "oh oh oh oh", "Oh oh oh" }, { "hey hey", "Hey hey" },
        { "uh huh", "Uh huh" }, { "ah ha", "Ah ha" }, { "whoa oh oh", "Whoa oh" },
        { "do re mi fa so la ti do", "Do re mi" }, { "a i u e o", "A i u e o" }, { "ka ki ku ke ko", "Ka ki ku" },
        { "ki ra ki ra", "Kira kira" }, { "su ki da yo", "Suki da yo" }, { "ai shi te ru", "Aishiteru" },
        { "ba by ba by", "Baby baby" }, { "an gel", "Angel" }, { "for ev er", "Forever" }, { "star light", "Starlight" },
        { "sug ar rush", "Sugar rush" }, { "can dy heart", "Candy heart" }, { "glit ter", "Glitter" }, { "dream er", "Dreamer" },
        { "on ly you", "Only you" }, { "stay with me", "Stay with me" }, { "hold me close", "Hold me close" },
        { "danc ing in the light", "Dancing light" }, { "pix el love", "Pixel love" }, { "cy ber heart", "Cyber heart" },
    };
    std::vector<Phrase> out;
    for (auto& l : lines) out.push_back (parsePhrase (l[0], l[1]));
    return out;
}
} // namespace vox
