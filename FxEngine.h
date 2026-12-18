#pragma once
// PsyCut - FxEngine v0.3
// "Always-on" bypassable effect rack in the spirit of Glitch 2: Loop, Repeater, Reverser,
// Gater, Filter, Crusher, Echo. Runs after the cut engine, tempo synced to the host
// (or to a free-running clock when the transport is stopped). Pure C++17.

#include "CutEngine.h"

namespace psycut
{

enum GatePattern { PatStraight = 0, PatOffbeat, PatEuclid, PatRandom, PatRolling };
enum FilterType  { FltLP = 0, FltHP, FltBP };

// random trigger shared by every effect: at each grid step the effect may fire (probability) and then
// stays engaged for 'hold' steps. Fully deterministic: same Seed + same song position = same pattern.
struct RandP    { bool seq = false; bool on = false; int gridIdx = 2; int holdIdx = 0; float prob = 0.5f; };

struct LoopP    { bool on = false; int lenIdx = 4; int back = 0; bool reverse = false; float mix = 1.0f; RandP rnd; };
struct RepeatP  { bool on = false; int intervalIdx = 2; int sliceIdx = 3; float decay = 0.15f; float gate = 1.0f; float chance = 1.0f; float mix = 1.0f; RandP rnd; };
struct ReverseP { bool on = false; int lenIdx = 2; float chance = 1.0f; float mix = 1.0f; RandP rnd; };
struct GateP    { bool on = false; int rateIdx = 3; int pattern = 0; int hits = 5; int rot = 0; float density = 0.6f;
                  float duty = 0.5f; float smoothMs = 3.0f; float depth = 1.0f; RandP rnd; };
struct FilterP  { bool on = false; int type = 0; float cutoffHz = 1200.0f; float res = 0.3f; float mix = 1.0f; RandP rnd; };
struct CrushP   { bool on = false; float bits = 6.0f; float rateDiv = 4.0f; float mix = 1.0f; RandP rnd; };
struct EchoP    { bool on = false; int timeIdx = 3; float feedback = 0.4f; bool pingpong = true; float tone = 0.6f; float mix = 0.35f; RandP rnd; };

struct FxParams
{
    LoopP loop; RepeatP rep; ReverseP rvs; GateP gate; FilterP flt; CrushP crh; EchoP echo;
    uint32_t flash = 0;     // momentary buttons: bit0..6 force the effect on while held
};

// ---- rate tables (in 16th notes) ---------------------------------------------------
inline double loopLen16 (int idx, double bar16)
{
    static const double t[7] = { 0.0, 8.0, 4.0, 2.0, 1.0, 0.5, 0.25 };
    idx = clampi (idx, 0, 6);
    return idx == 0 ? bar16 : t[idx];
}
inline double repInterval16 (int idx, double bar16)
{
    static const double t[4] = { 0.0, 8.0, 4.0, 2.0 };
    idx = clampi (idx, 0, 3);
    return idx == 0 ? bar16 : t[idx];
}
inline double repSlice16 (int idx)
{
    static const double t[7] = { 4.0, 2.0, 4.0 / 3.0, 1.0, 2.0 / 3.0, 0.5, 0.25 };
    return t[clampi (idx, 0, 6)];
}
inline double revLen16 (int idx)
{
    static const double t[4] = { 8.0, 4.0, 2.0, 1.0 };
    return t[clampi (idx, 0, 3)];
}
inline double gateRate16 (int idx)
{
    static const double t[6] = { 4.0, 2.0, 4.0 / 3.0, 1.0, 2.0 / 3.0, 0.5 };
    return t[clampi (idx, 0, 5)];
}
inline double echoTime16 (int idx)
{
    static const double t[7] = { 8.0, 4.0, 6.0, 2.0, 3.0, 4.0 / 3.0, 1.0 };
    return t[clampi (idx, 0, 6)];
}

inline double trigGrid16 (int idx, double bar16)
{
    static const double t[4] = { 1.0, 2.0, 4.0, 8.0 };
    idx = clampi (idx, 0, 5);
    return idx < 4 ? t[idx] : bar16 * (idx == 4 ? 1.0 : 2.0);
}
inline int trigHoldSteps (int idx)
{
    static const int t[5] = { 1, 2, 3, 4, 8 };
    return t[clampi (idx, 0, 4)];
}

// ---- history buffer with click-free jumping reader ---------------------------------
class SlicePlayer
{
public:
    void prepare (double sampleRate, double seconds)
    {
        int len = 1;
        const double need = sampleRate * seconds;
        while (len < need) len <<= 1;
        bufLen = len;
        mask = (int64_t) len - 1;
        for (auto& r : ring) r.assign ((size_t) bufLen, 0.0f);
        clear();
    }
    void clear()
    {
        for (auto& r : ring) std::fill (r.begin(), r.end(), 0.0f);
        wp = 0; newest = 0.0; haveHistory = false; xfRemaining = 0;
    }
    void resetHistory() { haveHistory = false; xfRemaining = 0; }
    int capacity() const { return bufLen; }

    void push (float l, float r)
    {
        ring[0][(size_t) (wp & mask)] = l;
        ring[1][(size_t) (wp & mask)] = r;
        newest = (double) wp;
        ++wp;
    }

    // wet signal at 'delaySamples' behind the newest sample. dir = +1 forward, -1 backwards reading.
    void read (double delaySamples, int dir, int fadeSamples, float& l, float& r)
    {
        const double target = newest - clampd (delaySamples, 0.0, (double) (bufLen - 8));
        if (! haveHistory)
        {
            haveHistory = true;
            xfRemaining = 0;
        }
        else
        {
            const double expected = prevTarget + (double) prevDir;
            if (std::fabs (target - expected) > 2.5)
            {
                oldPos = clampPos (expected);
                oldDir = prevDir;
                xfTotal = std::max (1, fadeSamples);
                xfRemaining = xfTotal;
            }
        }
        prevTarget = target;
        prevDir = dir;

        const double p = clampPos (target);
        l = interp (0, p);
        r = interp (1, p);
        if (xfRemaining > 0)
        {
            const float g = 1.0f - (float) xfRemaining / (float) xfTotal;
            const float wa = std::sqrt (1.0f - g), wb = std::sqrt (g);
            l = interp (0, oldPos) * wa + l * wb;
            r = interp (1, oldPos) * wa + r * wb;
            oldPos = clampPos (oldPos + (double) oldDir);
            --xfRemaining;
        }
    }

    // copy 'count' samples starting 'delaySamples' behind the newest sample
    void copyOut (double delaySamples, int count, float* dl, float* dr) const
    {
        const int64_t base = (int64_t) std::llround (newest - delaySamples);
        for (int i = 0; i < count; ++i)
        {
            const int64_t idx = base + i;
            if (idx < 0 || idx > (int64_t) newest) { dl[i] = dr[i] = 0.0f; continue; }
            dl[i] = ring[0][(size_t) (idx & mask)];
            dr[i] = ring[1][(size_t) (idx & mask)];
        }
    }

private:
    double clampPos (double pos) const { return std::max (newest - (double) (bufLen - 4), std::min (newest, pos)); }
    float interp (int ch, double pos) const
    {
        const double fl = std::floor (pos);
        const float frac = (float) (pos - fl);
        const auto i0 = (int64_t) fl;
        const float a = ring[ch][(size_t) (i0 & mask)];
        const float b = ring[ch][(size_t) ((i0 + 1) & mask)];
        return a + (b - a) * frac;
    }

    std::vector<float> ring[2];
    int bufLen = 0;
    int64_t mask = 0, wp = 0;
    double newest = 0.0;
    bool haveHistory = false;
    double prevTarget = 0.0, oldPos = 0.0;
    int prevDir = 1, oldDir = 1, xfRemaining = 0, xfTotal = 1;
};

// per-sample context shared by all effects
struct FxCtx
{
    double pos16 = 0, samples16 = 1, bar16 = 16, sr = 44100;
    int fade = 96, seed = 1;
    double bypassCoef = 0.01;
    double filterMod = 0, gateMod = 0, crushMod = 0, echoMod = 0;
};

inline double hash01 (int seed, int64_t a, uint64_t salt)
{
    return unit01 (mix64 ((uint64_t) (int64_t) seed * 0xA24BAED4963EE407ULL
                          ^ (uint64_t) a * 0x9FB21C651E98DF25ULL ^ salt * 0xD6E8FEB86659FD93ULL));
}

// Decides, per grid step, whether a randomly triggered effect is engaged. Stateless apart from a cache:
// the result only depends on (seed, step index, parameters), so it never depends on the host block size.
struct RandGate
{
    int64_t lastStep = INT64_MIN;
    uint64_t lastKey = 0;
    bool wasOn = false, engaged = true;

    bool update (const RandP& R, double pos16, double bar16, double bpm, const Params& p, uint64_t salt, bool probLfo)
    {
        if (! R.on) { wasOn = false; engaged = true; return true; }
        const double len = trigGrid16 (R.gridIdx, bar16);
        const auto step = (int64_t) std::floor (pos16 / len);
        Hasher H;
        H.u ((uint64_t) R.gridIdx); H.u ((uint64_t) R.holdIdx); H.f (R.prob); H.u ((uint64_t) (int64_t) p.seed);
        H.u ((uint64_t) std::llround (bar16 * 1000.0));
        if (wasOn && step == lastStep && H.h == lastKey) return engaged;
        wasOn = true; lastStep = step; lastKey = H.h;

        engaged = false;
        const int hold = trigHoldSteps (R.holdIdx);
        for (int j = 0; j < hold && ! engaged; ++j)
        {
            const int64_t s = step - j;
            double pr = (double) R.prob;
            if (probLfo) pr += modFor (p, DestFxProb, (double) s * len, bar16, bpm);
            engaged = hash01 (p.seed, s, salt) < clampd (pr, 0.0, 1.0);
        }
        return engaged;
    }
};

// =================================================================================
class FxChain
{
public:
    void prepare (double sampleRate, int numChannels)
    {
        sr = sampleRate;
        nch = std::min (2, std::max (1, numChannels));
        loop.ring.prepare (sr, 16.0);
        loop.cap = (int) (sr * 8.0);
        loop.bufL.assign ((size_t) loop.cap, 0.0f);
        loop.bufR.assign ((size_t) loop.cap, 0.0f);
        rep.sp.prepare (sr, 8.0);
        rvs.sp.prepare (sr, 8.0);
        echo.prepare (sr);
        reset();
    }

    void reset()
    {
        loop.ring.clear(); rep.sp.clear(); rvs.sp.clear();
        loop = LoopFx (std::move (loop)); // keep buffers
        loop.state = LoopFx::Idle; loop.g = 0; loop.wasOn = false;
        rep.g = 0; rep.wasOn = false; rvs.g = 0; rvs.wasOn = false;
        gate.g = 0; gate.env = 1.0f; flt.g = 0; flt.reset(); crh.g = 0;
        echo.clear();
        freePos16 = 0.0;
        sampleCounter = 0;
        mask = 0;
        rgLoop = rgRep = rgRvs = rgGate = rgFlt = rgCrh = rgEcho = RandGate();
    }

    void process (float* const* ch, int n, const Timing& t, const Params& p, const FxParams& f)
    {
        const double bpm = (t.bpm > 20.0 && t.bpm < 999.0) ? t.bpm : 120.0;
        FxCtx c;
        c.sr = sr;
        c.samples16 = (60.0 / bpm / 4.0) * sr;
        const double step16 = 1.0 / c.samples16;
        c.bar16 = barLength16 (t.sigNum, t.sigDen);
        c.fade = std::max (8, (int) (p.fadeMs * 0.001 * sr));
        c.seed = p.seed;
        c.bypassCoef = 1.0 - std::exp (-1.0 / (0.004 * sr));
        FxParams eff = f;
        bool probLfo = false;
        const bool anySeq = f.loop.rnd.seq || f.rep.rnd.seq || f.rvs.rnd.seq || f.gate.rnd.seq || f.flt.rnd.seq || f.crh.rnd.seq || f.echo.rnd.seq;
        for (auto& L : p.lfo) if (L.dest == DestFxProb && L.depth != 0.0f) probLfo = true;

        double pos16;
        // tiny bias so a sample sitting exactly on a grid line always lands on the same side (block-size independence)
        if (t.playing) { pos16 = t.ppq * 4.0 + 1e-6; freePos16 = pos16 + (double) n * step16; }
        else           { pos16 = freePos16;   freePos16 += (double) n * step16; }

        bool lfoFx = false;
        for (auto& L : p.lfo) if (L.dest >= DestFilter && L.dest <= DestEchoMix && L.depth != 0.0f) lfoFx = true;

        for (int i = 0; i < n; ++i, pos16 += step16, ++sampleCounter)
        {
            c.pos16 = pos16;
            const bool controlTick = (sampleCounter & 31u) == 0;
            if (lfoFx && controlTick)
            {
                c.filterMod = modFor (p, DestFilter,  pos16, c.bar16, bpm);
                c.gateMod   = modFor (p, DestGate,    pos16, c.bar16, bpm);
                c.crushMod  = modFor (p, DestCrush,   pos16, c.bar16, bpm);
                c.echoMod   = modFor (p, DestEchoMix, pos16, c.bar16, bpm);
            }
            else if (! lfoFx) { c.filterMod = c.gateMod = c.crushMod = c.echoMod = 0.0; }

            float l = ch[0][i];
            float r = nch > 1 ? ch[1][i] : l;

            // step-sequencer lane bits of the current step (same phrase-relative grid as the cut sequencer)
            uint32_t seqBits = 0;
            if (anySeq)
            {
                const double phraseLen = std::max (1, p.phraseBars) * c.bar16;
                const double inPhrase = pos16 - std::floor (pos16 / phraseLen) * phraseLen;
                const double stepLen = std::max (0.25, (double) p.stepLen16);
                const auto absStep = (int64_t) std::floor (inPhrase / stepLen);
                const int ns = clampi (p.stepCount, 1, kMaxSteps);
                seqBits = p.steps[(int) (((absStep % ns) + ns) % ns)].fx;
            }
            auto decide = [&] (RandGate& g, const RandP& R, int bit, uint64_t salt, bool armed)
            {
                const bool flash = ((f.flash >> bit) & 1u) != 0;
                bool res = true;
                if (R.on || R.seq)
                {
                    res = false;
                    if (R.on)  res = g.update (R, pos16, c.bar16, bpm, p, salt, probLfo);
                    if (R.seq) res = res || (((seqBits >> bit) & 1u) != 0);
                }
                return flash || (armed && res);
            };
            eff.loop.on = decide (rgLoop, f.loop.rnd, 0, 101, f.loop.on);
            eff.rep.on  = decide (rgRep,  f.rep.rnd,  1, 102, f.rep.on);
            eff.rvs.on  = decide (rgRvs,  f.rvs.rnd,  2, 103, f.rvs.on);
            eff.gate.on = decide (rgGate, f.gate.rnd, 3, 104, f.gate.on);
            eff.flt.on  = decide (rgFlt,  f.flt.rnd,  4, 105, f.flt.on);
            eff.crh.on  = decide (rgCrh,  f.crh.rnd,  5, 106, f.crh.on);
            eff.echo.on = decide (rgEcho, f.echo.rnd, 6, 107, f.echo.on);

            loop.tick (l, r, c, eff.loop);
            rep.tick  (l, r, c, eff.rep);
            rvs.tick  (l, r, c, eff.rvs);
            gate.tick (l, r, c, eff.gate);
            crh.tick  (l, r, c, eff.crh);
            flt.tick  (l, r, c, eff.flt, controlTick);
            echo.tick (l, r, c, eff.echo);

            ch[0][i] = l;
            if (nch > 1) ch[1][i] = r;
        }

        mask = (eff.loop.on ? 1u : 0u) | (eff.rep.on ? 2u : 0u) | (eff.rvs.on ? 4u : 0u) | (eff.gate.on ? 8u : 0u)
             | (eff.flt.on ? 16u : 0u) | (eff.crh.on ? 32u : 0u) | (eff.echo.on ? 64u : 0u);
    }

    // bit0..6: loop, repeater, reverser, gater, filter, crusher, echo currently engaged (armed AND triggered)
    uint32_t activeMask() const { return mask; }

private:
    // ---- LOOP: captures a grid-aligned slice and loops it until bypassed ------------
    struct LoopFx
    {
        enum State { Idle, Recording, Playing };
        SlicePlayer ring;
        std::vector<float> bufL, bufR;
        int cap = 0, Ls = 1;
        State state = Idle;
        double startPos16 = 0, len16 = 1;
        bool wasOn = false, rev = false;
        float g = 0.0f;

        void tick (float& l, float& r, const FxCtx& c, const LoopP& P)
        {
            ring.push (l, r);
            g += ((P.on ? 1.0f : 0.0f) - g) * (float) c.bypassCoef;

            if (P.on && ! wasOn) engage (c, P);
            if (! P.on) wasOn = false;
            if (state == Idle) return;
            if (! P.on && g < 1e-4f) { state = Idle; return; }

            const double x = c.pos16 - startPos16;
            if (state == Recording && x >= len16) state = Playing;
            const double phase = x - std::floor (x / len16) * len16;
            const double posF = clampd (phase / len16 * (double) Ls, 0.0, (double) Ls - 1.0);

            float wl = l, wr = r;
            if (state == Recording)
            {
                const int idx = clampi ((int) posF, 0, Ls - 1);
                bufL[(size_t) idx] = l; bufR[(size_t) idx] = r;
            }
            else
            {
                const double p2 = rev ? (double) (Ls - 1) - posF : posF;
                const int i0 = clampi ((int) std::floor (p2), 0, Ls - 1);
                const int i1 = (i0 + 1) % Ls;
                const float fr = (float) (p2 - std::floor (p2));
                wl = bufL[(size_t) i0] + (bufL[(size_t) i1] - bufL[(size_t) i0]) * fr;
                wr = bufR[(size_t) i0] + (bufR[(size_t) i1] - bufR[(size_t) i0]) * fr;
            }
            const float a = g * P.mix;
            l += (wl - l) * a;
            r += (wr - r) * a;
        }

        void engage (const FxCtx& c, const LoopP& P)
        {
            wasOn = true;
            rev = P.reverse;
            len16 = loopLen16 (P.lenIdx, c.bar16);
            startPos16 = std::floor (c.pos16 / len16) * len16;
            Ls = clampi ((int) std::llround (len16 * c.samples16), 16, cap);
            int back = std::max (0, P.back);
            if (rev && back < 1) back = 1;
            const int maxBack = (int) std::floor (((double) ring.capacity() - 64.0) / (len16 * c.samples16)) - 1;
            back = std::max (0, std::min (back, maxBack));
            if (rev && back < 1) back = 0;

            if (back >= 1)
            {
                const double d0 = (c.pos16 - startPos16 + (double) back * len16) * c.samples16;
                ring.copyOut (d0, Ls, bufL.data(), bufR.data());
                state = Playing;
            }
            else
            {
                const double passed = (c.pos16 - startPos16) * c.samples16;
                const int n0 = clampi ((int) passed, 0, Ls);
                std::fill (bufL.begin(), bufL.begin() + Ls, 0.0f);
                std::fill (bufR.begin(), bufR.begin() + Ls, 0.0f);
                if (n0 > 0) ring.copyOut ((double) n0, n0, bufL.data(), bufR.data());
                state = Recording;
            }
        }
    };

    // ---- REPEATER: re-captures every interval and repeats a short slice ------------
    struct RepeaterFx
    {
        SlicePlayer sp;
        float g = 0.0f, gateEnv = 1.0f;
        bool wasOn = false;
        int64_t lastK = -1; float kGain = 1.0f;

        void tick (float& l, float& r, const FxCtx& c, const RepeatP& P)
        {
            sp.push (l, r);
            g += ((P.on ? 1.0f : 0.0f) - g) * (float) c.bypassCoef;
            if (! P.on && g < 1e-4f) { wasOn = false; return; }
            if (! wasOn) { wasOn = true; sp.resetHistory(); gateEnv = 1.0f; }

            const double interval = repInterval16 (P.intervalIdx, c.bar16);
            const double slice = std::min (repSlice16 (P.sliceIdx), interval);
            const auto idx = (int64_t) std::floor (c.pos16 / interval);
            const double rel = c.pos16 - (double) idx * interval;
            const bool engaged = hash01 (c.seed, idx, 11) < (double) P.chance;

            float wl, wr;
            float gateTarget = 1.0f;
            double kGainNow = 1.0;
            if (engaged)
            {
                const auto k = (int64_t) std::floor (rel / slice);
                sp.read ((double) k * slice * c.samples16, 1, c.fade, wl, wr);
                if (k != lastK) { lastK = k; kGain = (float) std::pow (1.0 - (double) P.decay, (double) k); }
                kGainNow = kGain;
                const double sliceT = (rel - (double) k * slice) / slice;
                gateTarget = sliceT < (double) P.gate ? 1.0f : 0.0f;
            }
            else
            {
                sp.read (0.0, 1, c.fade, wl, wr);
                lastK = -1;
            }
            gateEnv += (gateTarget - gateEnv) * (float) (1.0 - std::exp (-1.0 / (0.0015 * c.sr)));
            const float amp = (float) kGainNow * gateEnv;
            const float a = g * P.mix;
            l += (wl * amp - l) * a;
            r += (wr * amp - r) * a;
        }
    };

    // ---- REVERSER: plays the previous window backwards -----------------------------
    struct ReverserFx
    {
        SlicePlayer sp;
        float g = 0.0f;
        bool wasOn = false;

        void tick (float& l, float& r, const FxCtx& c, const ReverseP& P)
        {
            sp.push (l, r);
            g += ((P.on ? 1.0f : 0.0f) - g) * (float) c.bypassCoef;
            if (! P.on && g < 1e-4f) { wasOn = false; return; }
            if (! wasOn) { wasOn = true; sp.resetHistory(); }

            const double len = revLen16 (P.lenIdx);
            const auto w = (int64_t) std::floor (c.pos16 / len);
            const double rel = c.pos16 - (double) w * len;
            const bool engaged = hash01 (c.seed, w, 23) < (double) P.chance;
            float wl, wr;
            if (engaged) sp.read (2.0 * rel * c.samples16, -1, c.fade, wl, wr);
            else         sp.read (0.0, 1, c.fade, wl, wr);
            const float a = g * P.mix;
            l += (wl - l) * a;
            r += (wr - r) * a;
        }
    };

    // ---- GATER ---------------------------------------------------------------------
    struct GaterFx
    {
        float g = 0.0f, env = 1.0f;

        static bool stepOn (const GateP& P, int64_t s, int seed)
        {
            const int i = (int) (((s % 16) + 16) % 16);
            switch (P.pattern)
            {
                case PatOffbeat: return (i & 1) == 1;
                case PatEuclid:  { const int h = clampi (P.hits, 1, 16); return (((i + P.rot) * h) % 16) < h; }
                case PatRandom:  return hash01 (seed, s, 31) < (double) P.density;
                case PatRolling: return (i % 4) != 3;
                default:         return true;
            }
        }

        void tick (float& l, float& r, const FxCtx& c, const GateP& P)
        {
            g += ((P.on ? 1.0f : 0.0f) - g) * (float) c.bypassCoef;
            if (! P.on && g < 1e-4f) { env = 1.0f; return; }
            const double stepLen = gateRate16 (P.rateIdx);
            const auto s = (int64_t) std::floor (c.pos16 / stepLen);
            const double frac = (c.pos16 - (double) s * stepLen) / stepLen;
            const double depth = clampd ((double) P.depth + c.gateMod, 0.0, 1.0);
            const bool open = stepOn (P, s, c.seed) && frac < (double) P.duty;
            const float target = open ? 1.0f : (float) (1.0 - depth);
            const double tau = std::max (0.0002, (double) P.smoothMs * 0.001);
            env += (target - env) * (float) (1.0 - std::exp (-1.0 / (tau * c.sr)));
            const float gain = 1.0f + (env - 1.0f) * g;
            l *= gain;
            r *= gain;
        }
    };

    // ---- FILTER (TPT state variable) -----------------------------------------------
    struct FilterFx
    {
        float g = 0.0f;
        double ic1[2] = { 0, 0 }, ic2[2] = { 0, 0 };
        double a1 = 0, a2 = 0, a3 = 0, kk = 1;
        double curLog = std::log (1200.0);
        bool init = false;

        void reset() { ic1[0] = ic1[1] = ic2[0] = ic2[1] = 0; init = false; }

        void updateCoefs (const FxCtx& c, const FilterP& P)
        {
            const double target = std::log (clampd ((double) P.cutoffHz * std::pow (2.0, c.filterMod * 5.0), 20.0, 20000.0));
            if (! init) { curLog = target; init = true; }
            curLog += (target - curLog) * 0.25;
            const double fc = std::min (std::exp (curLog), c.sr * 0.45);
            const double gg = std::tan (3.141592653589793 * fc / c.sr);
            const double Q = 0.55 + (double) P.res * (double) P.res * 14.0;
            kk = 1.0 / Q;
            a1 = 1.0 / (1.0 + gg * (gg + kk));
            a2 = gg * a1;
            a3 = gg * a2;
        }

        double run (int ch, double v0, int type)
        {
            const double v3 = v0 - ic2[ch];
            const double v1 = a1 * ic1[ch] + a2 * v3;
            const double v2 = ic2[ch] + a2 * ic1[ch] + a3 * v3;
            ic1[ch] = 2.0 * v1 - ic1[ch];
            ic2[ch] = 2.0 * v2 - ic2[ch];
            if (type == FltHP) return v0 - kk * v1 - v2;
            if (type == FltBP) return v1 * kk;
            return v2;
        }

        void tick (float& l, float& r, const FxCtx& c, const FilterP& P, bool controlTick)
        {
            g += ((P.on ? 1.0f : 0.0f) - g) * (float) c.bypassCoef;
            if (! P.on && g < 1e-4f) { reset(); return; }
            if (controlTick || ! init) updateCoefs (c, P);
            const float fl = (float) run (0, (double) l, P.type);
            const float fr = (float) run (1, (double) r, P.type);
            const float a = g * P.mix;
            l += (fl - l) * a;
            r += (fr - r) * a;
        }
    };

    // ---- CRUSHER -------------------------------------------------------------------
    struct CrusherFx
    {
        float g = 0.0f;
        double phase = 0, hl = 0, hr = 0;

        static double quant (double x, double bits)
        {
            if (bits >= 15.99) return x;
            const double lv = std::pow (2.0, bits - 1.0);
            return std::round (x * lv) / lv;
        }

        void tick (float& l, float& r, const FxCtx& c, const CrushP& P)
        {
            g += ((P.on ? 1.0f : 0.0f) - g) * (float) c.bypassCoef;
            if (! P.on && g < 1e-4f) return;
            const double bits = clampd ((double) P.bits - 7.0 * c.crushMod, 1.0, 16.0);
            const double rate = clampd ((double) P.rateDiv + 15.0 * std::max (0.0, c.crushMod), 1.0, 64.0);
            phase += 1.0;
            if (phase >= rate) { phase -= rate; hl = quant ((double) l, bits); hr = quant ((double) r, bits); }
            const float a = g * P.mix;
            l += ((float) hl - l) * a;
            r += ((float) hr - r) * a;
        }
    };

    // ---- ECHO ----------------------------------------------------------------------
    struct EchoFx
    {
        std::vector<float> bl, br;
        int64_t mask = 0, wp = 0;
        double curDelay = 0.0;
        float lpl = 0, lpr = 0, g = 0, tail = 0;
        double sr = 44100;

        void prepare (double sampleRate)
        {
            sr = sampleRate;
            int len = 1;
            while (len < sr * 4.5) len <<= 1;
            mask = (int64_t) len - 1;
            bl.assign ((size_t) len, 0.0f);
            br.assign ((size_t) len, 0.0f);
        }
        void clear()
        {
            std::fill (bl.begin(), bl.end(), 0.0f);
            std::fill (br.begin(), br.end(), 0.0f);
            wp = 0; curDelay = 0; lpl = lpr = 0; g = 0; tail = 0;
        }
        float rd (const std::vector<float>& b, double delay) const
        {
            const double pos = (double) wp - delay;
            const double fl = std::floor (pos);
            const float fr = (float) (pos - fl);
            const auto i0 = (int64_t) fl;
            const float a = b[(size_t) (i0 & mask)], c = b[(size_t) ((i0 + 1) & mask)];
            return a + (c - a) * fr;
        }

        void tick (float& l, float& r, const FxCtx& c, const EchoP& P)
        {
            g += ((P.on ? 1.0f : 0.0f) - g) * (float) c.bypassCoef;
            if (! P.on && g < 1e-4f && tail < 1e-5f) return;

            const double target = clampd (echoTime16 (P.timeIdx) * c.samples16, 32.0, (double) mask - 64.0);
            if (curDelay <= 0.0) curDelay = target;
            curDelay += (target - curDelay) * 0.0006;

            const float el = rd (bl, curDelay), er = rd (br, curDelay);
            const double fc = 300.0 + (double) P.tone * (double) P.tone * 15000.0;
            const float a = (float) (1.0 - std::exp (-6.283185307179586 * fc / c.sr));
            lpl += a * (el - lpl);
            lpr += a * (er - lpr);
            const float fb = std::min (0.95f, P.feedback);
            const float fl = P.pingpong ? lpr : lpl, fr = P.pingpong ? lpl : lpr;

            bl[(size_t) (wp & mask)] = l * g + fl * fb;
            br[(size_t) (wp & mask)] = r * g + fr * fb;
            ++wp;

            tail += (std::max (std::fabs (el), std::fabs (er)) - tail) * 0.001f;
            const float mixEff = (float) clampd ((double) P.mix + c.echoMod, 0.0, 1.0);
            l += el * mixEff;
            r += er * mixEff;
        }
    };

    double sr = 44100.0;
    int nch = 2;
    double freePos16 = 0.0;
    uint64_t sampleCounter = 0;
    uint32_t mask = 0;
    RandGate rgLoop, rgRep, rgRvs, rgGate, rgFlt, rgCrh, rgEcho;

    LoopFx loop;
    RepeaterFx rep;
    ReverserFx rvs;
    GaterFx gate;
    FilterFx flt;
    CrusherFx crh;
    EchoFx echo;
};

} // namespace psycut
