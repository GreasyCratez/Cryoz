// The front panel: programs, Bend off, sync, preset picks, value texts. Drives the plugin class itself.
#include "../src/Cryoz.cpp"
#include <cstdio>
#include <memory>
static int fails = 0;
static void check(bool ok, const char* what) { std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", what); if (!ok) ++fails; }
typedef std::vector<float> V;
static void play(Cryoz& g, const V& x, V& l, V& r, double bpm = 0, size_t from = 0, size_t to = ~size_t(0))
{
    for (size_t at = from; at < std::min(to, x.size()); at += 128)
    {
        const int n = int(std::min<size_t>(128, x.size() - at));
        const float* in[] = {&x[at], &x[at]}; float* out[] = {&l[at], &r[at]};
        mpc::ProcessContext c; c.inputs = in; c.outputs = out; c.numInputs = c.numOutputs = 2; c.numFrames = n; c.sampleRate = 44100;
        if (bpm > 0) { c.transport.valid = c.transport.tempoValid = true; c.transport.bpm = bpm; }
        g.process(c);
    }
}
int main()
{
    V x(44100 * 6, 0.f); uint32_t rng = 3;
    for (size_t i = 0; i < 44100 * 3; i++) { rng = rng * 1664525u + 1013904223u; const float n = float(int32_t(rng)) / 2147483648.f; x[i] = .25f * std::sin(6.2831853f * 110 * i / 44100.f) * ((i / 11025) & 1 ? .2f : 1.f) + .08f * n * std::exp(-float(i % 22050) / 1500.f); }
    V l(x.size()), r(x.size()), l2(x.size()), r2(x.size());
    auto g = std::make_unique<Cryoz>();
    std::printf("programs: %d\n", g->numPrograms());
    check(g->numPrograms() >= 25, "24 or more programs and Init");
    std::printf("  %-22s peak  rms dB (first 3 s)  tail dB (last second)\n", "");
    int bad = 0;
    for (int p = 0; p < g->numPrograms(); p++)
    {
        g->prepare(44100, 128); g->reset(); g->setProgram(p); play(*g, x, l, r, 90);
        float pk = 0; double a = 0, t = 0; bool fin = true;
        for (size_t i = 0; i < x.size(); i++) { fin &= std::isfinite(l[i]) && std::isfinite(r[i]); pk = std::max({pk, std::fabs(l[i]), std::fabs(r[i])}); if (i < 44100 * 3) a += l[i] * l[i]; if (i >= 44100 * 5) t += l[i] * l[i]; }
        std::printf("  %-22s %.2f  %6.1f  %6.1f\n", std::string(g->programName(p)).c_str(), pk, 10 * std::log10(a / (44100 * 3)), 10 * std::log10(t / 44100 + 1e-18));
        if (!fin || pk > .98f || a / (44100 * 3) < 1e-4) bad++;
    }
    check(bad == 0, "every program is finite, below full scale and not silent");
    {
        V ref(x.size()), refr(x.size());
        g->prepare(44100, 128); g->reset(); g->setProgram(0); play(*g, x, ref, refr);
        g->prepare(44100, 128); g->reset(); g->setProgram(0); for (int i = bLift; i <= bLoop; i++) g->set(i, i == bLoop ? 2.f : 90.f); play(*g, x, l, r);
        check(l == ref && r == refr, "Bend off: bit-identical whatever the bend knobs say");
        g->prepare(44100, 128); g->reset(); g->setProgram(0); for (int i = bLift; i <= bWhine; i++) g->set(i, 90.f); g->set(bBend, 1); play(*g, x, l, r);
        check(l != ref, "Bend on: it bends");
        g->prepare(44100, 128); g->reset(); g->setProgram(0); g->set(pOn, 0); play(*g, x, l, r);
        check(l == x && r == x, "Engage off: the input, bit for bit");
    }
    {
        g->prepare(44100, 128); g->reset(); g->setProgram(0); g->set(pDepth, 100);
        std::string t; g->set(pSync, 4); g->formatValue(pRate, g->get(pRate), t); check(t == "1/4", "Rate shows the note when synced");
        g->set(pSync, 0); g->formatValue(pRate, g->get(pRate), t); check(t.find("Hz") != std::string::npos, "and Hz when not");
        g->formatValue(pSpace, 0, t); check(t == "40 ms", "Space 0 reads 40 ms"); g->formatValue(pSpace, 100, t); check(t == "200 ms", "Space 100 reads 200 ms");
        g->set(pSync, 4); play(*g, x, l, r, 60); g->prepare(44100, 128); g->reset(); play(*g, x, l2, r2, 180);
        check(l != l2, "the synced LFO follows the tempo");
    }
    {
        // a preset pick mid-sound: no lone step, and the old tail is gone
        V s(44100 * 2); for (size_t i = 0; i < s.size(); i++) s[i] = .15f * std::sin(6.2831853f * 200 * i / 44100.f) * std::min(1.f, i / 500.f);
        float worst = 0;
        for (int p = 1; p < g->numPrograms(); p++)
        {
            g->prepare(44100, 128); g->reset(); g->setProgram(p - 1); V o(s.size()), q(s.size());
            play(*g, s, o, q, 90, 0, 44032); g->setProgram(p); play(*g, s, o, q, 90, 44032);
            // the house click test: each second difference against the median of the 440 samples round it
            std::vector<float> d(2400), w;
            for (size_t i = 0; i < d.size(); i++) { const size_t k = 44032 - 400 + i; d[i] = std::fabs(o[k] - 2 * o[k - 1] + o[k - 2]); }
            for (size_t i = 220; i + 220 < d.size(); i++)
            {
                if (d[i] < .0006f) continue;
                w.assign(d.begin() + long(i) - 220, d.begin() + long(i) + 220); std::nth_element(w.begin(), w.begin() + 220, w.end());
                const float v = d[i] / std::max(w[220], 1e-5f);
                if (v > 6) std::printf("    %s -> %s at %d: %.5f x%.1f\n", std::string(g->programName(p - 1)).c_str(), std::string(g->programName(p)).c_str(), int(i) - 400, d[i], v), i += 2400;
                worst = std::max(worst, v);
            }
        }
        std::printf("  preset picks: worst second difference x%.1f of the median\n", worst);
        check(worst <= 6, "preset picks do not click");
        g->prepare(44100, 128); g->reset(); g->setProgram(3); play(*g, x, l, r, 90, 0, 44100 * 3); g->setProgram(1); V z(x.size(), 0.f); play(*g, z, l, r, 90);
        double e = 0; for (size_t i = 4410; i < 44100; i++) e += l[i] * l[i];
        check(10 * std::log10(e / 39690 + 1e-18) < -70, "a preset pick drops the old tail");
    }
    std::printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails != 0;
}
