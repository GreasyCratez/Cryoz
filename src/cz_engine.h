// cz_engine.h - Cryoz: one bucket-brigade line, six taps, a cold metal room. No host code, so the tests run it alone.
//
//   in (L+R)/2 -> soft preamp -> + feedback -> soft limiter -> pre-emphasis -> anti-alias (4th order)
//             -> ONE line on a virtual clock (1664 samples = 3328 stages), read at six taps
//             -> tap mix (and a second, alternating mix for Width) -> reconstruction (4th order) -> de-emphasis
//             -> Level (soft clip when hot) -> Mix with the dry (never filtered; a hot sum is rounded off above 0.68)
//   feedback: reconstructed mix -> damping -> low cut -> soft saturation -> back to the line input.
//
// Space moves the clock and nothing else, so the six taps keep their ratios, what is inside bends in pitch, and the
// bandwidth falls with the clock. The delay of the two filters is taken off the taps, so the echoes land on time.
// Every number is our own reading; the maker publishes the chip and the longest time, not the values.
//
// MIT, (c) 2026 GreasyCratez.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace cz {

constexpr float kPi = 3.14159265358979f;
constexpr int kTaps = 6;
constexpr int kLen = 1664;                 // one sample of the line = two stages of the chip
constexpr int kBuf = 2048;                 // power of two
constexpr int kChunk = 16;                 // control rate
constexpr float kTime[kTaps] = {198, 331, 597, 863, 1395, 1664};           // stages 396 662 1194 1726 2790 3328, halved
constexpr float kWeight[kTaps] = {.70f, .80f, -.65f, .75f, -.60f, .90f};   // tap mix (scaled to unit power below)
constexpr float kSide[kTaps] = {1, -1, 1, -1, 1, -1};                      // Width: added left, taken off right
constexpr float kMinT = .040f, kMaxT = .200f;                              // longest tap, Space 0 and 100

inline float clampf(float x, float lo, float hi) { return x < hi ? (x > lo ? x : lo) : hi; }   // a NaN becomes hi
inline float lerp(float a, float b, float k) { return a + (b - a) * k; }
inline float soft(float x) { return x / std::sqrt(1.f + x * x); }
inline float ceiling(float x, float knee, float room)
{
    const float a = std::fabs(x);
    return a < knee ? x : std::copysign(knee + room * soft((a - knee) / room), x);
}
inline float timeOf(float space) { return kMinT * std::pow(kMaxT / kMinT, clampf(space, 0, 1)); }
// Feedback 0..1 -> loop gain as a share of the gain that just sustains itself
inline float loopOf(float k)
{
    k = clampf(k, 0, 1);
    return k < .85f ? std::pow(k / .85f, 1.15f) : lerp(1.f, 1.7f, (k - .85f) / .15f);
}

struct Settings
{
    float trim = 1, level = .6f;                       // trim linear; level knob 0..1
    float rate = .6f, depth = 0, space = .5f, mix = .45f, feedback = .4f;
    bool engage = true, tails = false, freeze = false;
    float voicing = 1;                                 // 0 = the first version (darker), 1 = the second
    float grit = 0, damp = 0, lowKeep = 0, width = 0, noise = 0, duck = 0;
    // bends 0..1, loop: 0 stock, 1 inverted, 2 short (first tap only)
    float lift = 0, starve = 0, leak = 0, order = 0, drift = 0, whine = 0;
    int loop = 0;
};

struct Rng
{
    uint32_t s = 0x2545F491u;
    float uni() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return float(s >> 8) * (1.f / 16777216.f); }
    float bi() { return uni() * 2 - 1; }
};

// 2-pole state-variable low-pass (TPT)
struct Svf
{
    float a1 = 1, a2 = 0, a3 = 0, s1 = 0, s2 = 0;
    void set(float g, float q) { const float k = 1.f / q; a1 = 1.f / (1.f + g * (g + k)); a2 = g * a1; a3 = g * a2; }
    float lp(float x) { const float v3 = x - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3; s1 = 2 * v1 - s1; s2 = 2 * v2 - s2; return v2; }
    void clear() { s1 = s2 = 0; }
};

// one-pole low-pass (TPT), and a high shelf built on it with its exact inverse
struct Pole
{
    float s = 0;
    float lp(float x, float G) { const float v = (x - s) * G, y = v + s; s = y + v; return y; }
    float boost(float x, float G, float k) { const float l = lp(x, G); return x + k * (x - l); }
    float cut(float y, float G, float k) { const float x = (y + k * (1 - G) * s) / (1 + k * (1 - G)); lp(x, G); return x; }
};

struct Engine
{
    void prepare(float rate)
    {
        sr = clampf(rate, 8000, 384000);
        float p = 0;
        for (float w : kWeight) p += w * w;
        for (int i = 0; i < kTaps; i++) wt[i] = kWeight[i] / std::sqrt(p);
        // the largest gain of the tap mix anywhere in the band the line passes: the loop's self-oscillation point
        float peak = 1;
        for (int k = 1; k <= 3000; k++)
        {
            const float w = 2 * kPi * .40f * k / 3000.f;           // cycles per line sample, up to the filter corner
            float re = 0, im = 0;
            for (int i = 0; i < kTaps; i++) { re += wt[i] * std::cos(w * kTime[i]); im -= wt[i] * std::sin(w * kTime[i]); }
            const float x = .40f * k / 3000.f / .36f, f = 1.f / (1.f + x * x * x * x * x * x * x * x);
            peak = std::max(peak, std::sqrt(re * re + im * im) * f);
        }
        onset = 1.f / peak;
        reset();
    }
    void reset()
    {
        clearLine();
        first = true; tick = 0; lfoPh = 0; lfo = 0; duckEnv = 0; flushAt = 1; flushing = false; cleared = false;
        liftLeft = dropLeft = 0; liftTap = 0; wander = 0; wanderTo = 0; whinePh = 0; phase = 0; rng = Rng();
        lifted = dropZ = 0;
    }
    // a program change: fade the wet out, empty the line, carry on. No click, and no old tail under a new sound.
    void flush() { if (!first) flushing = true; }
    float delayTime() const { return sT; }             // seconds, longest tap, as the clock stands
    float lfoValue() const { return lfo; }

    void process(const Settings& s, const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        for (int at = 0; at < n;)
        {
            const int m = std::min(n - at, kChunk - tick);
            if (tick == 0) control(s);
            run(s, inL + at, inR + at, outL + at, outR + at, m);
            tick = (tick + m) % kChunk;
            at += m;
        }
    }

private:
    enum Ramp { rOn, rDry, rWet, rTrim, rTails, rFb, rDrive, rGrit, rDamp, rKeep, rWidth, rNoise, rDuck, rLeak, rDrift, rWhine, rFreeze, rInvert, rShort, rStarve, rOrder, rMake, kRamps };

    void clearLine()
    {
        std::memset(buf, 0, sizeof buf);
        w = 0; hM = lM = hS = lS = hF = lF = 0; prevIn = 0;
        aa1.clear(); aa2.clear(); rcM1.clear(); rcM2.clear(); rcS1.clear(); rcS2.clear(); rcF1.clear(); rcF2.clear();
        emph = deM = deS = deF = damp = cut = lowL1 = lowL2 = lowR1 = lowR2 = Pole();
        fbv = 0; dc = Pole();
    }

    void control(const Settings& s)
    {
        const float dt = kChunk / sr;
        const bool now = first;
        first = false;
        auto sm = [&](float& v, float to, float tau) { v = now ? to : v + (to - v) * (1 - std::exp(-dt / tau)); };

        // ---- the clock: the knob glides like a real one ----
        const float want = std::log(timeOf(s.space));
        logT = now ? want : logT + (want - logT) * (1 - std::exp(-dt / .07f));
        sT = std::exp(logT);
        sm(sDepth, clampf(s.depth, 0, 1), .02f);
        if (s.depth <= 0 && sDepth < 1e-4f) sDepth = 0;
        sm(sSpace, clampf(s.space, 0, 1), .07f);
        lfoPh += clampf(s.rate, .001f, 45) * dt;
        lfoPh -= std::floor(lfoPh);
        const float u = 1 - std::fabs(2 * lfoPh - 1);                               // triangle 0..1
        lfo = 2 * (std::exp(1.2f * u) - 1) / (std::exp(1.2f) - 1) - 1;              // moderately exponential
        const float swing = std::pow(sDepth, 1.6f) * lerp(.50f, .22f, sSpace);       // octaves either way

        // ---- bends on the clock and the taps ----
        const float starve = clampf(s.starve, 0, 1);
        if (rng.uni() < dt * 3) wanderTo = rng.bi();
        wander += (wanderTo - wander) * dt * 6;
        const float sag = starve * (clampf(duckEnv * 3, 0, 1) * .9f + .35f * (wander + 1) * .5f);
        if (liftLeft > 0) liftLeft -= kChunk;
        else if (s.lift > 0 && rng.uni() < dt * (1 + 9 * s.lift)) { liftLeft = int(sr * (.05f + .3f * rng.uni() * s.lift)); liftTap = int(rng.uni() * 5.999f); }
        if (dropLeft > 0) dropLeft -= kChunk;
        else if (s.leak > 0 && rng.uni() < s.leak * s.leak * dt * 6) dropLeft = int(sr * (.006f + .05f * rng.uni()));

        // ---- clock ratio and filters ----
        const float fc = kLen / sT;                                                 // line samples a second
        const float ratio = clampf(fc * std::exp2(lfo * swing - sag) / sr, .02f, 8);
        ratioStep = now ? 0 : (ratio - ratioNow) / kChunk;
        if (now) ratioNow = ratio;
        sm(sVoice, clampf(s.voicing, 0, 1), .03f);
        const float fcut = std::min(std::min(fc * lerp(.34f, .40f, sVoice), lerp(4600.f, 6600.f, sVoice)), .42f * sr);
        const float g = std::tan(kPi * fcut / sr);
        aa1.set(g, .5412f); aa2.set(g, 1.3066f);
        rcM1.set(g, .5412f); rcM2.set(g, 1.3066f); rcS1.set(g, .5412f); rcS2.set(g, 1.3066f); rcF1.set(g, .5412f); rcF2.set(g, 1.3066f);
        // the delay of the two filters (2.613 / 2 pi fc each), the straight-line output (one tick) and the output average
        lag = std::min(fc * (2 * 2.613f) / (2 * kPi * fcut) + 1.f + .5f * fc / sr, 40.f);
        auto G = [this](float hz) { const float t = std::tan(kPi * clampf(hz, 5, .45f * sr) / sr); return t / (1 + t); };
        Ge = G(std::min(1600.f, fcut * .5f));
        Gdamp = G(9000.f * std::pow(500.f / 9000.f, clampf(s.damp, 0, 1)));
        Gcut = G(lerp(75.f, 190.f, sVoice));
        sm(sKeepHz, 40.f + 360.f * clampf(s.lowKeep, 0, 1), .03f);
        Gkeep = G(sKeepHz);
        Gdc = G(20.f);

        // ---- gains, each run to its new value sample by sample ----
        const float mix = clampf(s.mix, 0, 1), lev = clampf(s.level, 0, 1);
        float to[kRamps];
        to[rOn] = s.engage ? 1.f : 0.f;
        to[rDry] = mix >= 1 ? 0.f : std::cos(mix * kPi * .5f);
        const float ring = std::min(1.f, s.freeze ? 0.f : loopOf(s.feedback));     // a ringing room is louder: hold it back
        to[rWet] = std::sin(mix * kPi * .5f) * 2.8f * lev * lev * std::sqrt(1 - .72f * ring * ring);
        to[rTrim] = s.trim;
        to[rTails] = s.tails ? 1.f : 0.f;
        to[rFb] = s.freeze ? 0.f : onset * loopOf(s.feedback);
        to[rDrive] = 1 + 7 * clampf(s.grit, 0, 1) * clampf(s.grit, 0, 1);
        to[rGrit] = clampf(s.grit * 8, 0, 1);
        to[rDamp] = clampf(s.damp * 8, 0, 1);
        to[rKeep] = clampf(s.lowKeep * 8, 0, 1);
        to[rWidth] = clampf(s.width, 0, 1);
        to[rNoise] = clampf(s.noise, 0, 1) * clampf(s.noise, 0, 1) * .025f;
        to[rDuck] = clampf(s.duck, 0, 1);
        to[rLeak] = clampf(s.leak, 0, 1);
        to[rDrift] = clampf(s.drift, 0, 1);
        to[rWhine] = clampf(s.whine, 0, 1);
        to[rFreeze] = s.freeze ? 1.f : 0.f;
        to[rInvert] = s.loop == 1 ? 1.f : 0.f;
        to[rShort] = s.loop == 2 ? 1.f : 0.f;
        to[rStarve] = starve;
        to[rOrder] = clampf(s.order, 0, 1);
        to[rMake] = 1.f / std::pow(to[rDrive], .75f);
        for (int k = 0; k < kRamps; k++)
        {
            if (now) { val[k] = cur[k] = to[k]; step[k] = 0; continue; }
            cur[k] = val[k];
            val[k] += (to[k] - val[k]) * (1 - std::exp(-dt / .012f));
            if (std::fabs(val[k] - to[k]) < 1e-4f) val[k] = to[k];
            step[k] = (val[k] - cur[k]) / kChunk;
        }
    }

    float read(float d) const
    {
        const int i = int(d);
        const float f = d - float(i);
        const float a = buf[(w - i) & (kBuf - 1)], b = buf[(w - i - 1) & (kBuf - 1)];
        return a + (b - a) * f;
    }

    void run(const Settings& s, const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        const bool bypassed = !s.engage && val[rOn] == 0 && cur[rOn] <= 1e-4f && !s.tails && val[rTails] == 0;
        if (bypassed)
        {
            if (!cleared) { clearLine(); cleared = true; }
            cur[rOn] = 0;
            for (int i = 0; i < n; i++) { outL[i] = inL[i]; outR[i] = inR[i]; }
            return;
        }
        cleared = false;
        const float up = 1 - std::exp(-1.f / (.004f * sr)), down = 1 - std::exp(-1.f / (.2f * sr));
        const float aLift = 1 - std::exp(-1.f / (.004f * sr));
        for (int i = 0; i < n; i++)
        {
            for (int k = 0; k < kRamps; k++) cur[k] += step[k];
            const float rawL = inL[i], rawR = inR[i];
            const float xl = rawL > -8 && rawL < 8 ? rawL : 0.f, xr = rawR > -8 && rawR < 8 ? rawR : 0.f;
            const float a = std::max(std::fabs(xl), std::fabs(xr));
            duckEnv += (a > duckEnv ? up : down) * (a - duckEnv);
            if (flushing || flushAt < 1)
            {
                if (flushing) { flushAt -= 1.f / (.008f * sr); if (flushAt <= 0) { flushAt = 0; flushing = false; clearLine(); } }
                else flushAt = std::min(1.f, flushAt + 1.f / (.02f * sr));
            }
            const float fade = flushAt * flushAt * (3 - 2 * flushAt);
            lifted += aLift * ((liftLeft > 0 && s.lift > 0 ? 1.f : 0.f) - lifted);
            dropZ += aLift * ((dropLeft > 0 && s.leak > 0 ? 1.f : 0.f) - dropZ);

            // ---- preamp, feedback, limiter, pre-emphasis, anti-alias ----
            const float freeze = cur[rFreeze], on = cur[rOn], drive = cur[rDrive];
            float pre = .5f * (xl + xr);
            pre = ceiling(pre, .6f, .5f);
            if (cur[rGrit] > 0)
            {
                const float y = (soft(drive * pre + .18f) - soft(.18f)) * cur[rMake];
                pre += (y - pre) * cur[rGrit];
            }
            pre -= dc.lp(pre, Gdc);
            float v = pre * on * (1 - freeze) * fade + fbv;          // after a clear, the input comes back gently
            v = ceiling(v, .42f, .34f);
            const float drift = cur[rDrift];
            if (drift > 0)
            {
                const float bias = drift * (.25f + .2f * wander);
                v += (soft(2.5f * (v + bias * .3f)) * .4f - soft(.75f * bias) * .4f - v) * drift;
            }
            v = emph.boost(v, Ge, .9f);
            v = aa2.lp(aa1.lp(v + 1e-18f));
            v += cur[rNoise] * rng.bi();

            // ---- the line: one clock, six taps ----
            ratioNow += ratioStep;
            float outM = 0, outS = 0, outF = 0, left = 1;
            const float shortLoop = cur[rShort], leak = cur[rLeak], order = cur[rOrder];
            for (int guard = 0; guard < 10; ++guard)
            {
                const float toTick = (1 - phase) / ratioNow;
                if (toTick >= left)
                {
                    const float k = 1 - phase - .5f * ratioNow * left;
                    outM += (hM - (hM - lM) * k) * left; outS += (hS - (hS - lS) * k) * left; outF += (hF - (hF - lF) * k) * left;
                    phase += ratioNow * left;
                    break;
                }
                const float k = .5f * (1 - phase);
                outM += (hM - (hM - lM) * k) * toTick; outS += (hS - (hS - lS) * k) * toTick; outF += (hF - (hF - lF) * k) * toTick;
                left -= toTick;
                phase = 0;
                w = (w + 1) & (kBuf - 1);
                const float in = lerp(prevIn, v, 1 - left);
                buf[w] = freeze > 0 ? lerp(in, buf[(w - kLen) & (kBuf - 1)], freeze) : in;
                lM = hM; lS = hS; lF = hF;
                hM = hS = 0;
                float firstTap = 0;
                for (int t = 0; t < kTaps; t++)
                {
                    float y = read(clampf(kTime[t] - lag, 1, kBuf - 4));
                    // out of order: the leg is crossfaded to another tap's place, not slid there
                    if (order > 0) y += (read(clampf(kTime[(t + 2) % kTaps] * (t & 1 ? .93f : 1.07f) - lag, 1, kBuf - 4)) - y) * order;
                    if (leak > 0) y *= 1 - leak * .75f * (kTime[t] / kLen);
                    float g = wt[t];
                    if (lifted > 1e-4f && t == liftTap) g *= 1 - lifted;
                    hM += g * y; hS += g * kSide[t] * y;
                    if (t == 0) firstTap = y;
                }
                hF = lerp(hM, firstTap * .9f, shortLoop);
            }
            prevIn = v;
            if (!(std::fabs(outM) < 8 && std::fabs(outF) < 8 && std::fabs(outS) < 8)) { clearLine(); outM = outS = outF = 0; }

            // ---- reconstruction, de-emphasis, feedback ----
            const float mono = deM.cut(rcM2.lp(rcM1.lp(outM)), Ge, .9f);
            const float side = deS.cut(rcS2.lp(rcS1.lp(outS)), Ge, .9f);
            float back = deF.cut(rcF2.lp(rcF1.lp(outF)), Ge, .9f);
            back += (damp.lp(back, Gdamp) - back) * cur[rDamp];
            back -= cut.lp(back, Gcut);
            back *= cur[rFb] * (1 - 2 * cur[rInvert]) * fade;
            fbv = ceiling(back, .2f, .22f);

            // ---- wet: width, noise of the bends, low keep, level, duck ----
            const float duck = 1 - cur[rDuck] * clampf(duckEnv * 9, 0, 1) * .92f;
            float wl = mono + side * cur[rWidth] * .9f, wr = mono - side * cur[rWidth] * .9f;
            const float whine = cur[rWhine];
            if (whine > 0 || leak > 0)
            {
                whinePh += .5f * ratioNow; whinePh -= std::floor(whinePh);
                const float tone = std::sin(2 * kPi * whinePh) * whine * whine * .045f * (.25f + clampf(duckEnv * 4, 0, 1));
                const float gap = 1 - dropZ * leak * .9f;
                wl = wl * gap + tone; wr = wr * gap + tone;
            }
            // two high-passes in a row for Low Keep
            const float h1l = wl - lowL1.lp(wl, Gkeep), h2l = h1l - lowL2.lp(h1l, Gkeep);
            const float h1r = wr - lowR1.lp(wr, Gkeep), h2r = h1r - lowR2.lp(h1r, Gkeep);
            wl += (h2l - wl) * cur[rKeep];
            wr += (h2r - wr) * cur[rKeep];
            const float wetG = cur[rWet] * duck * fade;
            const float ol = ceiling(wl * wetG, .5f, .42f), orr = ceiling(wr * wetG, .5f, .42f);

            // ---- the output: dry untouched; bypass bit exact, or with the tails ringing on ----
            const float tails = std::max(on, cur[rTails]);
            const float dry = lerp(1.f, cur[rDry] * cur[rTrim], on), wetTrim = lerp(1.f, cur[rTrim], on) * tails;
            if (on <= 0 && tails <= 0) { outL[i] = rawL; outR[i] = rawR; }
            else
            {
                // hot sums are rounded off (under full scale). With the wet at nothing the dry is left exactly alone.
                const float k = std::min(1.f, cur[rWet] * 8) * on;
                float yl = xl * dry + ol * wetTrim, yr = xr * dry + orr * wetTrim;
                if (k > 0) { yl += (ceiling(yl, .68f, .21f) - yl) * k; yr += (ceiling(yr, .68f, .21f) - yr) * k; }
                outL[i] = yl; outR[i] = yr;
            }
        }
    }

    float buf[kBuf];
    float wt[kTaps]{}, onset = .5f, sr = 44100;
    int w = 0, tick = 0, liftLeft = 0, liftTap = 0, dropLeft = 0;
    bool first = true, cleared = false, flushing = false;
    float phase = 0, prevIn = 0, hM = 0, lM = 0, hS = 0, lS = 0, hF = 0, lF = 0;
    Svf aa1, aa2, rcM1, rcM2, rcS1, rcS2, rcF1, rcF2;
    Pole emph, deM, deS, deF, damp, cut, dc, lowL1, lowL2, lowR1, lowR2;
    float fbv = 0, logT = 0, sT = .09f, sDepth = 0, sSpace = .5f, sVoice = 1, sKeepHz = 40;
    float ratioNow = 1, ratioStep = 0, lag = 3, Ge = .1f, Gdamp = .5f, Gcut = .01f, Gkeep = .01f, Gdc = .002f;
    float cur[kRamps]{}, val[kRamps]{}, step[kRamps]{};
    float lfoPh = 0, lfo = 0, duckEnv = 0, flushAt = 1, wander = 0, wanderTo = 0, whinePh = 0, lifted = 0, dropZ = 0;
    Rng rng;
};

}  // namespace cz
