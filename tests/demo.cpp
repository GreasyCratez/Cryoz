// Renders listening demos (own drums, 808, chords, bass) through some programs: build/demos/<source>__<program>.wav
#include "../src/Cryoz.cpp"
#include <cstdio>
#include <memory>
#include <string>
static void wav(const std::string& p, const std::vector<float>& l, const std::vector<float>& r)
{
    FILE* f = std::fopen(p.c_str(), "wb"); if (!f) return;
    const uint32_t n = uint32_t(l.size()), d = n * 4, v[11] = {0x46464952, 36 + d, 0x45564157, 0x20746d66, 16, 0x00020001, 44100, 176400, 0x00100004, 0x61746164, d};
    std::fwrite(v, 4, 11, f);
    for (uint32_t i = 0; i < n; i++) { int16_t s[2] = {int16_t(std::max(-1.f, std::min(1.f, l[i])) * 32767), int16_t(std::max(-1.f, std::min(1.f, r[i])) * 32767)}; std::fwrite(s, 2, 2, f); }
    std::fclose(f);
}
int main(int, char** a)
{
    const float sr = 44100, bpm = 90, q = 60 / bpm * sr;
    const size_t N = size_t(q * 8 + 3 * sr);
    std::vector<float> drums(N), sub(N), chord(N), bass(N);
    uint32_t rng = 5; auto noise = [&] { rng = rng * 1664525u + 1013904223u; return float(int32_t(rng)) / 2147483648.f; };
    auto add = [&](std::vector<float>& o, float at, float len, auto fn) { const size_t s = size_t(at * q); for (size_t i = 0; i < size_t(len * sr) && s + i < N; i++) o[s + i] += fn(float(i) / sr); };
    for (int bar = 0; bar < 2; bar++)
    {
        for (float k : {0.f, 1.75f, 2.5f}) { float ph = 0; add(drums, bar * 4 + k, .3f, [&](float t) { ph += (48 + 110 * std::exp(-t * 32)) / sr; return .55f * std::sin(6.2832f * ph) * std::exp(-t * 11); }); }
        for (float k : {1.f, 3.f}) add(drums, bar * 4 + k, .22f, [&](float t) { return .26f * noise() * std::exp(-t * 22) + .25f * std::sin(6.2832f * 190 * t) * std::exp(-t * 28); });
        for (int h = 0; h < 8; h++) { float z = 0; add(drums, bar * 4 + h * .5f, .05f, [&](float t) { const float n = noise(), y = n - z; z = n; return .07f * y * std::exp(-t * 90); }); }
        for (float k : {0.f, 1.5f}) { float ph = 0; add(sub, bar * 4 + k * 1.6f, 1.4f, [&](float t) { ph += (44 + 90 * std::exp(-t * 25)) / sr; return .5f * std::sin(6.2832f * ph) * std::exp(-t * 2.2f) * std::min(1.f, t * 900); }); }
        static const float ch[2][4] = {{220, 261.63f, 329.63f, 392}, {174.61f, 220, 261.63f, 329.63f}};
        for (float at : {0.f, 2.f}) for (int v = 0; v < 4; v++) { const float f = ch[bar][v]; add(chord, bar * 4 + at + v * .02f, 1.0f, [&](float t) { return .10f * std::sin(6.2832f * f * t + 1.6f * std::exp(-t * 5) * std::sin(6.2832f * f * t)) * std::min(1.f, t * 300) * std::exp(-t * 2.6f) * std::min(1.f, (1.f - t) * 20); }); }
        static const float bn[8] = {55, 55, 65.4f, 55, 43.65f, 43.65f, 49, 55};
        for (int h = 0; h < 8; h++) add(bass, bar * 4 + h * .5f, .3f, [&](float t) { const float f = bn[h]; float y = 0; for (int k = 1; k < 8; k++) y += std::sin(6.2832f * f * k * t) / k * std::exp(-t * 3 * k); return .22f * y * std::min(1.f, t * 400) * std::min(1.f, (.3f - t) * 40); });
    }
    const std::vector<float>* src[4] = {&drums, &sub, &chord, &bass};
    const char* sn[4] = {"drums", "808", "chord", "bass"};
    for (int s = 0; s < 4; s++)
    {
        std::vector<float> l = *src[s];
        wav(std::string(a[1]) + "/" + sn[s] + "__dry.wav", l, l);
        auto g = std::make_unique<Cryoz>();
        for (int i = 0; i < g->numPrograms(); i++)
        {
            const std::string pn = g->programName(i);
            if (!(i == 0 || pn == "Tiled Stairwell" || pn == "Long Sleep" || pn == "Pipe Organ Frost" || pn == "Cold Chorus" || pn == "Hull Drone" || pn == "Service Duct")) continue;
            g->prepare(sr, 128); g->reset(); g->setProgram(i);
            std::vector<float> o(N), r(N);
            for (size_t at = 0; at + 128 <= N; at += 128)
            {
                const float* in[2] = {&(*src[s])[at], &(*src[s])[at]}; float* out[2] = {&o[at], &r[at]};
                mpc::ProcessContext c; c.inputs = in; c.outputs = out; c.numInputs = c.numOutputs = 2; c.numFrames = 128;
                c.transport.valid = c.transport.tempoValid = true; c.transport.bpm = bpm;
                g->process(c);
            }
            std::string f = pn; for (char& c : f) if (c == ' ') c = '-';
            wav(std::string(a[1]) + "/" + sn[s] + "__" + f + ".wav", o, r);
        }
    }
}
