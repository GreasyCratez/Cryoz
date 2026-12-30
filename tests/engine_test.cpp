// Cryoz engine tests: python tools/run_tests.py. Prints what it measures and fails on what must hold.
#include "../src/cz_engine.h"
#include <chrono>
#include <cstdio>
#include <functional>
#include <memory>
#include <vector>
using namespace cz;
using V = std::vector<float>;
static int fails = 0;
static void check(bool ok, const char* what) { std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", what); if (!ok) ++fails; }
struct Out { V l, r; };
static const float SR = 44100;
static std::unique_ptr<Engine> E(new Engine);
static Out run(const Settings& s, const V& x, int block = 128, std::function<void(size_t, Settings&)> move = nullptr, bool fresh = true)
{
    if (fresh) E->prepare(SR);
    Out o; o.l.resize(x.size()); o.r.resize(x.size());
    Settings now = s;
    for (size_t at = 0; at < x.size(); at += size_t(block)) { const int n = int(std::min(x.size() - at, size_t(block))); if (move) move(at, now); E->process(now, &x[at], &x[at], &o.l[at], &o.r[at], n); }
    return o;
}
static float rms(const V& x, double a, double b) { double s = 0; size_t i0 = size_t(a * SR), i1 = std::min(x.size(), size_t(b * SR)); for (size_t i = i0; i < i1; i++) s += double(x[i]) * x[i]; return float(std::sqrt(s / double(i1 - i0))); }
static float db(float x) { return 20 * std::log10(std::max(x, 1e-9f)); }
static float peak(const V& x) { float m = 0; for (float v : x) m = std::max(m, std::fabs(v)); return m; }
static bool finite(const Out& o) { for (float v : o.l) if (!std::isfinite(v)) return false; for (float v : o.r) if (!std::isfinite(v)) return false; return true; }
static V sine(float f, float a, float sec) { V x(size_t(sec * SR)); for (size_t i = 0; i < x.size(); i++) x[i] = a * std::sin(6.283185307 * f * double(i) / SR) * std::min(1.f, i / (.02f * SR)); return x; }
static V burst(float a, float on, float total) { V x(size_t(total * SR), 0.f); uint32_t r = 7; float z = 0; for (size_t i = 0; i < size_t(on * SR); i++) { r = r * 1664525u + 1013904223u; z += .35f * (float(int32_t(r)) / 2147483648.f - z); x[i] = a * 2.5f * z; } return x; }
static Settings wetOnly() { Settings s; s.mix = 1; s.depth = 0; s.feedback = 0; s.level = .6f; return s; }

int main()
{
    std::printf("dry and bypass\n");
    { const V x = burst(.5f, 1, 1.5f); Settings s = wetOnly(); s.engage = false; Out o = run(s, x); check(o.l == x && o.r == x, "bypass is the input, bit for bit");
      s = Settings(); s.mix = 0; o = run(s, x); check(o.l == x && o.r == x, "Mix 0 is the input, bit for bit (dry flat by construction)"); }

    std::printf("six taps at 5 Space settings (ms; stages 396 662 1194 1726 2790 3328)\n");
    float worstMs = 0, worstPc = 0;
    for (float sp : {0.f, .25f, .5f, .75f, 1.f})
    {
        V x(size_t(.4f * SR), 0.f); x[2000] = .2f;
        Settings s = wetOnly(); s.space = sp; Out o = run(s, x);
        const float T = timeOf(sp);
        std::printf("  Space %3.0f  longest %5.1f |", sp * 100, T * 1000);
        float got[6];
        for (int t = 0; t < 6; t++)
        {
            const float want = T * kTime[t] / kLen;
            const int c = 2000 + int(want * SR), h = int(.0022f * SR * (sp == 0 ? .8f : 1.5f));
            int k = c; for (int i = std::max(2000, c - h); i < c + h; i++) if (std::fabs(o.l[i]) > std::fabs(o.l[k])) k = i;
            got[t] = (k - 2000) / SR;
            std::printf(" %6.1f", got[t] * 1000);
            worstMs = std::max(worstMs, std::fabs(got[t] - want) * 1000);
        }
        std::printf(" | ratios");
        for (int t = 0; t < 6; t++) { std::printf(" %.3f", got[t] / got[5]); worstPc = std::max(worstPc, std::fabs(got[t] / got[5] - kTime[t] / kLen)); }
        std::printf("\n");
    }
    std::printf("  worst time error %.2f ms, worst ratio error %.4f of the longest tap\n", worstMs, worstPc);
    check(worstMs < .6f && worstPc < .012f, "taps keep their places at every Space setting");

    std::printf("bandwidth of the longest tap (-6 dB against 500 Hz)\n");
    for (int voi = 0; voi < 2; voi++)
    {
        std::printf("  Voicing %s:", voi ? "Second" : "First ");
        float last = 1e9f; bool falls = true;
        for (float sp : {0.f, .25f, .5f, .75f, 1.f})
        {
            V x(size_t(.4f * SR), 0.f); x[2000] = .2f;
            Settings s = wetOnly(); s.space = sp; s.voicing = float(voi); Out o = run(s, x);
            const int c = 2000 + int(timeOf(sp) * SR), h = int(.0016f * SR);
            auto mag = [&](float f) { double re = 0, im = 0; for (int i = c - h; i < c + h; i++) { const double w = .5 + .5 * std::cos(3.14159265 * (i - c) / h), p = 6.283185307 * f * i / SR; re += o.l[i] * w * std::cos(p); im += o.l[i] * w * std::sin(p); } return std::sqrt(re * re + im * im); };
            const double ref = mag(500); float f = 600; while (f < 15000 && mag(f) > .5 * ref) f += 50;
            std::printf("  %3.0f: %5.0f Hz", sp * 100, f);
            if (f > last + 100) falls = false;
            last = f;
        }
        std::printf("\n"); check(falls, "bandwidth never rises as time grows");
    }

    std::printf("decay (RT60 from a noise burst, s) and self-oscillation\n");
    for (float sp : {.1f, .5f, 1.f})
    {
        std::printf("  Space %3.0f:", sp * 100);
        float prev = 0; bool mono = true; float onsetAt = 2;
        for (float fb : {0.f, .25f, .5f, .7f, .8f, .9f, 1.f})
        {
            const V x = burst(.2f, .1f, 14); Settings s = wetOnly(); s.space = sp; s.feedback = fb; Out o = run(s, x);
            const float ref = db(rms(o.l, .02, .3));
            float t = 0; for (float a = .1f; a < 13.8f; a += .1f) if (db(rms(o.l, a, a + .15f)) > ref - 60) t = a;
            const bool sings = db(rms(o.l, 13, 14)) > -40;
            if (sings && onsetAt > 1) onsetAt = fb;
            std::printf("  fb %3.0f %s%.1f", fb * 100, sings ? "sings " : "", sings ? double(db(rms(o.l, 13, 14))) : double(t));
            if (!sings && t + .15f < prev) mono = false;
            prev = t;
        }
        std::printf("\n");
        check(mono, "decay grows with Feedback"); check(onsetAt >= .84f && onsetAt <= 1.f, "it sings only at the top of the knob, and it does sing there");
    }
    std::printf("60 s at full Feedback with loud material on top, everything turned up\n");
    for (float sp : {0.f, .5f, 1.f})
    {
        V x = burst(.9f, 60, 60); for (float& v : x) v = clampf(v, -.9f, .9f); Settings s; s.mix = .5f; s.feedback = 1; s.space = sp; s.grit = 1; s.width = 1; s.level = 1; s.depth = 1; s.rate = 7;
        Out o = run(s, x); std::printf("  Space %3.0f: peak %.2f\n", sp * 100, peak(o.l)); check(finite(o) && peak(o.l) < 1.9f, "bounded, no NaN");
        s.mix = 1; x = burst(.9f, 1, 60); o = run(s, x); std::printf("    wet only, after 1 s of input: peak %.2f, last second %.1f dB\n", peak(o.l), db(rms(o.l, 59, 60))); check(peak(o.l) < .93f, "the wet never passes its ceiling");
    }
    { const V x = burst(.3f, .5f, 30); Settings s = wetOnly(); s.feedback = .7f; Out o = run(s, x); std::printf("  30 s after: %.1f dB\n", db(rms(o.l, 29, 30))); check(rms(o.l, 29, 30) < 1e-7f, "silent after the input stops"); }
    { V x = burst(.3f, .5f, 2); x[9000] = NAN; x[9001] = 1e30f; Settings s; s.feedback = .9f; Out o = run(s, x); bool ok = true; for (size_t i = 9100; i < o.l.size(); i++) ok &= std::isfinite(o.l[i]) && std::fabs(o.l[i]) < 2; check(ok, "a NaN at the input does not stick"); }

    std::printf("freeze\n");
    { V x = burst(.3f, 1, 70); Settings s = wetOnly(); s.space = .7f; Out o = run(s, x, 128, [](size_t at, Settings& n) { n.freeze = at > size_t(.9f * SR); });
      const float a = db(rms(o.l, 2, 7)), b = db(rms(o.l, 62, 67)); std::printf("  held: %.2f dB at 2 s, %.2f dB at 62 s\n", a, b); check(std::fabs(a - b) < 1 && a > -45, "a frozen room neither fades nor grows"); }

    std::printf("LFO\n");
    { E->prepare(SR); Settings s; s.depth = 1; for (float rate : {.03f, .6f, 5.f, 35.f}) { s.rate = rate; E->prepare(SR); float z[64]{}, o[64], p[64]; int cross = 0; float prev = E->lfoValue(), lo = 9, hi = -9; const float sec = rate < .1f ? 200 : 20; const int blocks = int(sec * SR / 16); for (int b = 0; b < blocks; b++) { E->process(s, z, z, o, p, 16); const float v = E->lfoValue(); if (prev < 0 && v >= 0) cross++; prev = v; lo = std::min(lo, v); hi = std::max(hi, v); } std::printf("  Rate %5.2f Hz: measured %.3f Hz, range %.2f .. %.2f\n", rate, cross / sec, lo, hi); check(std::fabs(cross / sec - rate) < .06f * rate + .01f, "rate"); }
      s.rate = 1; E->prepare(SR); float z[64]{}, o[64], p[64]; std::printf("  shape over one period (16ths):"); for (int k = 0; k < 16; k++) { for (int b = 0; b < int(SR / 16 / 16); b++) E->process(s, z, z, o, p, 16); std::printf(" %+.2f", E->lfoValue()); } std::printf("\n"); }
    { const V x = sine(700, .1f, 3); Settings s = wetOnly(); s.depth = 0; s.rate = .03f; Out a = run(s, x); s.rate = 35; Out b = run(s, x); check(a.l == b.l, "Depth 0: the LFO is truly off"); }
    { std::printf("  pitch bend on a 1 kHz tone, one tap alone is not possible; spread of zero crossings, Rate 1.5 Hz (cents)\n");
      for (float sp : {0.f, .5f, 1.f}) { std::printf("    Space %3.0f:", sp * 100); for (float dep : {.25f, .5f, 1.f}) { const V x = sine(1000, .1f, 6); Settings s = wetOnly(); s.space = sp; s.depth = dep; s.rate = 1.5f; s.order = 0; Out o = run(s, x);
          std::vector<float> c; float prev = 0; double last = 0, acc = 0; int k = 0; for (size_t i = size_t(SR); i < size_t(5.9f * SR); i++) { if (prev < 0 && o.l[i] >= 0) { const double t = i - o.l[i] / (o.l[i] - prev); if (last > 0) { acc += t - last; if (++k == 8) { c.push_back(float(1200 * std::log2(8 * SR / acc / 1000))); k = 0; acc = 0; } } last = t; } prev = o.l[i]; }
          std::sort(c.begin(), c.end()); std::printf("  Depth %3.0f %+5.0f/%+5.0f", dep * 100, c[c.size() / 20], c[c.size() * 19 / 20]); } std::printf("\n"); } }

    std::printf("aliasing and images: what is left of a tone's output after the tone itself is taken out (dB below it)\n");
    for (float sp : {0.f, .5f, 1.f}) for (float f : {700.f, 2000.f, 9000.f})
    {
        const V x = sine(f, .2f, 2); Settings s = wetOnly(); s.space = sp; Out o = run(s, x);
        const size_t a = size_t(SR), n = size_t(.5f * SR); double c = 0, q = 0, all = 0;
        for (size_t i = a; i < a + n; i++) { const double p = 6.283185307 * f * double(i) / SR; c += o.l[i] * std::cos(p); q += o.l[i] * std::sin(p); all += double(o.l[i]) * o.l[i]; }
        const double tone = 2 * (c * c + q * q) / (double(n) * n), mean = all / n;
        std::printf("  Space %3.0f, %4.0f Hz in: out %6.1f dB re in, residue %6.1f dB re in\n", sp * 100, f, db(float(std::sqrt(mean) / (.2 / std::sqrt(2.)))), db(float(std::sqrt(std::max(mean - tone, 0.)) / (.2 / std::sqrt(2.)))));
        if (f < 3000) check(std::sqrt(std::max(mean - tone, 0.)) < .06 * .2, "alias and image residue under -24 dB of the input");
        if (f > 8000) check(std::sqrt(mean) < .1 * .2, "a tone above the band is held back 20 dB or more");
    }

    std::printf("width and mono sum\n");
    { const V x = burst(.15f, 2, 3); Settings s = wetOnly(); s.feedback = .5f; Out a = run(s, x); check(a.l == a.r, "Width 0: the wet is mono"); s.width = 1; Out b = run(s, x);
      double d = 0, m = 0, sd = 0; for (size_t i = 0; i < x.size(); i++) { const double sum = .5 * (b.l[i] + b.r[i]); d += (sum - a.l[i]) * (sum - a.l[i]); m += double(a.l[i]) * a.l[i]; sd += .25 * (b.l[i] - b.r[i]) * (double(b.l[i]) - b.r[i]); }
      std::printf("  side %.1f dB re mid; mono sum differs from Width 0 by %.1f dB\n", db(float(std::sqrt(sd / m))), db(float(std::sqrt(d / m)))); check(d < .001 * m, "Width keeps the mono sum"); check(sd > .1 * m, "Width is wide"); }

    std::printf("levels, wet only, Level 60: out against in (noise)\n");
    for (float sp : {0.f, .5f, 1.f}) for (float fb : {0.f, .48f, .75f})
    { const V x = burst(.2f, 6, 6); Settings s = wetOnly(); s.space = sp; s.feedback = fb; Out o = run(s, x); std::printf("  Space %3.0f fb %2.0f: %+.1f dB\n", sp * 100, fb * 100, db(rms(o.l, 2, 6) / rms(x, 2, 6))); }
    std::printf("loud then quiet (2 s loud, 2 s 20 dB down), wet only: each part against its input\n");
    { V x = burst(.4f, 8, 8); for (size_t i = 0; i < x.size(); i++) if ((i / size_t(2 * SR)) & 1) x[i] *= .1f; Settings s = wetOnly(); s.feedback = .6f; Out o = run(s, x); const float a = db(rms(o.l, 4.5, 6) / rms(x, 4.5, 6)), b = db(rms(o.l, 6.8, 8) / rms(x, 6.8, 8)); std::printf("  loud %+.1f dB, quiet %+.1f dB\n", a, b); check(std::fabs(a - b) < 2.5f, "quiet playing is not buried or lifted"); }

    std::printf("Voicing, Grit, Damp, Low Keep, Duck: dB at 60 / 200 / 1k / 2.5k Hz, wet, Space 30\n");
    { auto row = [](const char* n, std::function<void(Settings&)> mv) { std::printf("  %-12s", n); for (float f : {60.f, 200.f, 1000.f, 2500.f}) { double e = 0; for (int k = -2; k <= 2; k++) { const V x = sine(f * (1 + .03f * k), .1f, 1); Settings s = wetOnly(); s.space = .3f; mv(s); Out o = run(s, x); e += std::pow(rms(o.l, .5, 1) / (.1 / 1.414), 2); } std::printf(" %6.1f", 10 * std::log10(e / 5)); } std::printf("\n"); };
      row("stock", [](Settings&) {}); row("First", [](Settings& s) { s.voicing = 0; }); row("Grit 100", [](Settings& s) { s.grit = 1; }); row("Low Keep 100", [](Settings& s) { s.lowKeep = 1; }); row("Duck 100", [](Settings& s) { s.duck = 1; }); }

    std::printf("tail on bypass\n");
    { const V x = burst(.3f, 1, 4); Settings s; s.feedback = .7f; s.tails = true; Out o = run(s, x, 128, [](size_t at, Settings& n) { n.engage = at < size_t(1.05f * SR); });
      std::printf("  after switching off at 1.05 s: %.1f dB at 1.2..1.5 s\n", db(rms(o.l, 1.2, 1.5))); check(rms(o.l, 1.2, 1.5) > 1e-3f, "Tails on: the room rings out");
      s.tails = false; o = run(s, x, 128, [](size_t at, Settings& n) { n.engage = at < size_t(.5f * SR); }); bool same = true; for (size_t i = size_t(.7f * SR); i < x.size(); i++) same &= o.l[i] == x[i]; check(same, "Tails off: the input, bit for bit, soon after"); }

    std::printf("blocks and rates\n");
    { const V x = burst(.3f, 2, 2); Settings s; s.feedback = .7f; s.depth = .6f; s.width = .5f; s.grit = .4f; Out a = run(s, x, 512), b = run(s, x, 37); float m = 0; for (size_t i = 0; i < x.size(); i++) m = std::max(m, std::fabs(a.l[i] - b.l[i])); check(m < 1e-6f, "block size does not change the sound");
      for (float sr : {22050.f, 96000.f, 192000.f}) { E->prepare(sr); V o(x.size()), p(x.size()); E->process(s, x.data(), x.data(), o.data(), p.data(), int(x.size())); Out q{o, p}; check(finite(q) && peak(o) < 1.5f, "stable at another sample rate"); } }

    std::printf("clicks: every control stepped every 11000 samples on one quiet sine (largest second difference over the median around it)\n");
    {
        const V x = sine(200, .15f, 4);
        auto step = [&](const char* n, std::function<void(Settings&, int)> f, bool sound, bool flush = false) {
            Settings s; s.mix = .5f; s.feedback = sound ? .6f : 0; s.depth = .15f; s.space = .5f;
            E->prepare(SR);
            int last = 0;
            Out o = run(s, x, 128, [&](size_t at, Settings& q) { const int k = int(at / 11000); f(q, k); if (flush && k != last) E->flush(); last = k; }, false);
            float worst = 0, at = 0;
            std::vector<float> d(x.size(), 0.f); for (size_t i = 2; i < x.size(); i++) d[i] = std::fabs(o.l[i] - 2 * o.l[i - 1] + o.l[i - 2]);
            std::vector<float> w;
            for (size_t i = 11000; i + 221 < x.size(); i++) { if (d[i] < .0006f) continue; w.assign(d.begin() + i - 220, d.begin() + i + 220); std::nth_element(w.begin(), w.begin() + 220, w.end()); const float r = d[i] / std::max(w[220], 1e-5f); if (r > worst) { worst = r; at = i / SR; } }
            std::printf("  %-10s %s x%.1f%s", n, sound ? "fed " : "idle", worst, worst > 0 ? "" : " (nothing over 0.0006)"); if (worst > 6) std::printf("  at %.4f s", at); std::printf("\n"); check(worst <= 6, n); };
        for (int snd = 0; snd < 2; snd++)
        {
            const bool S = snd;
            step("space", [](Settings& s, int k) { s.space = k & 1 ? .9f : .1f; }, S);
            step("level", [](Settings& s, int k) { s.level = k & 1 ? 1.f : 0.f; }, S);
            step("mix", [](Settings& s, int k) { s.mix = k & 1 ? 1.f : 0.f; }, S);
            step("feedback", [](Settings& s, int k) { s.feedback = k & 1 ? .95f : 0.f; }, S);
            step("depth", [](Settings& s, int k) { s.depth = k & 1 ? 1.f : 0.f; }, S);
            step("rate", [](Settings& s, int k) { s.rate = k & 1 ? 20.f : .05f; }, S);
            step("engage", [](Settings& s, int k) { s.engage = !(k & 1); }, S);
            step("tails", [](Settings& s, int k) { s.tails = true; s.engage = !(k & 1); }, S);
            step("voicing", [](Settings& s, int k) { s.voicing = float(k & 1); }, S);
            step("grit", [](Settings& s, int k) { s.grit = float(k & 1); }, S);
            step("damp", [](Settings& s, int k) { s.damp = float(k & 1); }, S);
            step("low keep", [](Settings& s, int k) { s.lowKeep = float(k & 1); }, S);
            step("width", [](Settings& s, int k) { s.width = float(k & 1); }, S);
            step("duck", [](Settings& s, int k) { s.duck = float(k & 1); }, S);
            step("freeze", [](Settings& s, int k) { s.freeze = k & 1; }, S);
            step("trim", [](Settings& s, int k) { s.trim = k & 1 ? 2.f : .5f; }, S);
            step("lift", [](Settings& s, int k) { s.lift = float(k & 1); }, S);
            step("starve", [](Settings& s, int k) { s.starve = float(k & 1); }, S);
            step("shuffle", [](Settings& s, int k) { s.order = float(k & 1); }, S);
            step("drift", [](Settings& s, int k) { s.drift = float(k & 1); }, S);
            step("loop", [](Settings& s, int k) { s.loop = k % 3; }, S);
            step("program", [](Settings& s, int k) { s.space = (k % 3) * .45f; s.feedback = k & 1 ? .8f : .3f; s.mix = k & 1 ? .7f : .3f; s.voicing = float(k & 1); }, S, true);
        }
    }

    std::printf("CPU (best of 5, 10 s of audio, everything on)\n");
    { const V x = burst(.2f, 10, 10); Settings s; s.feedback = .8f; s.depth = 1; s.rate = 7; s.space = 0; s.width = 1; s.grit = 1; s.lowKeep = 1; s.damp = 1; s.duck = 1; s.lift = s.leak = s.drift = s.whine = s.order = s.starve = 1;
      double best = 1e9; for (int k = 0; k < 5; k++) { const auto a = std::chrono::steady_clock::now(); Out o = run(s, x); best = std::min(best, std::chrono::duration<double>(std::chrono::steady_clock::now() - a).count()); } std::printf("  %.2f %% of one core\n", best * 10); check(best * 10 < 2, "under 2 %"); }
    std::printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails != 0;
}
