// Cryoz - a bucket-brigade room: one delay chip, six taps, a cold metal reverb that rings and flutters.
// The sound is made in cz_engine.h; this file is the front panel: parameters, programs and the clock of the LFO.
//
// input -> preamp -> one bucket line on a virtual clock (six taps) -> Level -> Mix; feedback round the line.
//
// MIT, (c) 2026 GreasyCratez.
#include "mpc_plugin.h"
#include "gc_preset_report.h"
#include "cz_engine.h"

#include <atomic>
#include <cstdio>
#include <initializer_list>
#include <utility>

namespace {
// Order and ids are permanent once released.
enum P { pOutput, pRate, pSpace, pLevel, pDepth, pMix, pFeedback, pOn, pSync, pWidth, pVoicing, pGrit, pDamp, pKeep, pNoise, pDuck, pTails, pFreeze,
         bLift, bStarve, bLeak, bOrder, bDrift, bWhine, bLoop, bBend, kCount };
constexpr int kSyncs = 9;
const char* const kSyncName[kSyncs] = {"Off", "2 bar", "1 bar", "1/2", "1/4", "1/8.", "1/8", "1/8T", "1/16"};
const float kBeats[kSyncs] = {0, 8, 4, 2, 1, .75f, .5f, 1 / 3.f, .25f};     // one swing of the LFO, in quarter notes
}

class Cryoz : public mpc::Plugin
{
    static mpc::PluginInfo infoForHost()
    {
        mpc::PluginInfo i;
        i.name = "Cryoz"; i.vendor = "GreasyCratez";
        i.uniqueId = MPC_FOURCC('C', 'r', 'y', 'z');
        i.version = 1000; i.isInstrument = false;
        i.numInputs = i.numOutputs = 2; i.tailSamples = 44100 * 6;
        return i;
    }

    cz::Engine engine;
    float sr = 44100;
    float last[kCount]{};
    bool first = true;
    std::atomic<float> bpm{120.f};

public:
    Cryoz() : mpc::Plugin(infoForHost())
    {
        addParam(mpc::floatParam("output", "Output", -12, 12, 0, "", 1));             // our output trim; harmless when the host nudges it
        addParam(mpc::logParam("rate", "Rate", .03f, 35, .6f, "", 2));               // LFO speed on the clock
        addParam(mpc::intParam("space", "Space", 0, 100, 55, ""));                    // the clock: longest tap 40 .. 200 ms
        addParam(mpc::intParam("level", "Level", 0, 100, 60, ""));                    // wet level, soft clip when hot
        addParam(mpc::intParam("depth", "Depth", 0, 100, 22, ""));                    // LFO amount, 0 = off
        addParam(mpc::intParam("mix", "Mix", 0, 100, 45, ""));
        addParam(mpc::intParam("feedback", "Feedback", 0, 100, 58, ""));              // above about 85 it sings by itself
        addParam(mpc::boolParam("on", "Engage", true));
        addParam(mpc::choiceParam("sync", "Sync", {"Off", "2 bar", "1 bar", "1/2", "1/4", "1/8.", "1/8", "1/8T", "1/16"}, 0));
        addParam(mpc::intParam("width", "Width", 0, 100, 0, ""));                     // 0 = mono wet like the pedal
        addParam(mpc::choiceParam("voicing", "Voicing", {"First", "Second"}, 1));     // darker / brighter and tighter
        addParam(mpc::intParam("grit", "Grit", 0, 100, 0, ""));
        addParam(mpc::intParam("damp", "Damp", 0, 100, 0, ""));                       // the repeats lose their top
        addParam(mpc::intParam("low_keep", "Low Keep", 0, 100, 0, ""));               // lows kept out of the wet
        addParam(mpc::intParam("noise", "Noise", 0, 100, 0, ""));
        addParam(mpc::intParam("duck", "Duck", 0, 100, 0, ""));
        addParam(mpc::boolParam("tails", "Tails", false));                            // bypass lets the room ring out
        addParam(mpc::boolParam("freeze", "Freeze", false));                          // the buckets feed themselves
        addParam(mpc::intParam("b_lift", "Lift", 0, 100, 0, ""));
        addParam(mpc::intParam("b_starve", "Starve", 0, 100, 0, ""));
        addParam(mpc::intParam("b_leak", "Leak", 0, 100, 0, ""));
        addParam(mpc::intParam("b_order", "Shuffle", 0, 100, 0, ""));
        addParam(mpc::intParam("b_drift", "Drift", 0, 100, 0, ""));
        addParam(mpc::intParam("b_whine", "Whine", 0, 100, 0, ""));
        addParam(mpc::choiceParam("b_loop", "Loop", {"Stock", "Invert", "Short"}, 0));
        addParam(mpc::boolParam("b_bend", "Bend", false));
        programs();
    }

    void prepare(double rate, int) override
    {
        sr = float(rate > 0 ? rate : 44100);
        engine.prepare(sr);
        first = true;
    }
    void reset() override { engine.reset(); first = true; }

    bool formatValue(int i, float v, std::string& out) override
    {
        char s[32];
        if (i == pOutput) std::snprintf(s, sizeof s, v > .04f ? "+%.1f dB" : v < -.04f ? "%.1f dB" : "0.0 dB", double(v));
        else if (i == pRate)
        {
            const int y = getInt(pSync);
            if (y > 0 && y < kSyncs) { out = kSyncName[y]; return true; }
            std::snprintf(s, sizeof s, v < 1 ? "%.2f Hz" : "%.1f Hz", double(v));
        }
        else if (i == pSpace) std::snprintf(s, sizeof s, "%d ms", int(cz::timeOf(v * .01f) * 1000 + .5f));
        else if (i == pDepth && v < .5f) std::snprintf(s, sizeof s, "Off");
        else if (i == pOn || i == pSync || i == pVoicing || i == pTails || i == pFreeze || i == bLoop || i == bBend) return false;
        else std::snprintf(s, sizeof s, "%d %%", int(v + .5f));
        out = s; return true;
    }

    void process(mpc::ProcessContext& ctx) override
    {
        const int n = ctx.numFrames;
        if (n <= 0 || ctx.numOutputs < 1 || !ctx.outputs) return;
        float t[kCount];
        for (int i = 0; i < kCount; i++) t[i] = get(i);
        if (!first)
        {
            int moved = 0;
            for (int i = 0; i < kCount; i++) moved += t[i] != last[i];
            if (moved >= 4) engine.flush();                          // a program, not a hand
        }
        std::copy(t, t + kCount, last);
        first = false;

        if (ctx.transport.valid && ctx.transport.tempoValid && ctx.transport.bpm >= 20 && ctx.transport.bpm <= 400)
            bpm.store(float(ctx.transport.bpm), std::memory_order_relaxed);

        cz::Settings s;
        s.trim = std::pow(10.f, t[pOutput] * .05f);
        s.level = t[pLevel] * .01f; s.depth = t[pDepth] * .01f; s.space = t[pSpace] * .01f; s.mix = t[pMix] * .01f;
        s.feedback = t[pFeedback] * .01f; s.width = t[pWidth] * .01f; s.voicing = t[pVoicing]; s.grit = t[pGrit] * .01f;
        s.damp = t[pDamp] * .01f; s.lowKeep = t[pKeep] * .01f; s.noise = t[pNoise] * .01f; s.duck = t[pDuck] * .01f;
        s.engage = t[pOn] > .5f; s.tails = t[pTails] > .5f; s.freeze = t[pFreeze] > .5f;
        const int y = std::max(0, std::min(kSyncs - 1, int(t[pSync] + .5f)));
        s.rate = y ? bpm.load(std::memory_order_relaxed) / (60 * kBeats[y]) : t[pRate];
        if (t[bBend] > .5f)
        {
            s.lift = t[bLift] * .01f; s.starve = t[bStarve] * .01f; s.leak = t[bLeak] * .01f; s.order = t[bOrder] * .01f;
            s.drift = t[bDrift] * .01f; s.whine = t[bWhine] * .01f; s.loop = int(t[bLoop] + .5f);
        }

        // In-place buffers are fine: every frame is read before it is written. Missing channels get a scratch block.
        const float* in[2] = {nullptr, nullptr};
        for (int c = 0; c < 2; c++) if (ctx.inputs && ctx.numInputs > 0) in[c] = ctx.inputs[std::min(c, ctx.numInputs - 1)];
        float zero[64], spare[64];
        for (int at = 0; at < n;)
        {
            const int m = std::min(n - at, 64);
            if (!in[0] || !in[1]) std::fill(zero, zero + m, 0.f);
            engine.process(s, in[0] ? in[0] + at : zero, in[1] ? in[1] + at : zero, ctx.outputs[0] + at,
                           ctx.numOutputs > 1 && ctx.outputs[1] ? ctx.outputs[1] + at : spare, m);
            at += m;
        }
    }

private:
    using Set = std::initializer_list<std::pair<int, float>>;
    void prog(const char* name, Set set)
    {
        std::vector<float> v = {0, .6f, 55, 60, 22, 45, 58, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
        for (auto& p : set) v[(size_t)p.first] = p.second;
        addProgram(name, v);
    }
    void programs()
    {
        prog("Init", {});
        // rooms
        prog("Tin Ward", {{pSpace, 30}, {pFeedback, 55}, {pDepth, 14}, {pRate, .35f}, {pWidth, 40}});
        prog("Tiled Stairwell", {{pSpace, 62}, {pFeedback, 62}, {pDepth, 18}, {pWidth, 55}, {pMix, 42}});
        prog("Walk-In Freezer", {{pSpace, 45}, {pFeedback, 68}, {pDepth, 26}, {pRate, .2f}, {pDamp, 25}, {pWidth, 35}});
        prog("Long Sleep", {{pSpace, 92}, {pFeedback, 72}, {pDepth, 20}, {pRate, .15f}, {pWidth, 60}, {pMix, 48}});
        prog("Service Duct", {{pSpace, 8}, {pFeedback, 72}, {pDepth, 8}, {pMix, 50}, {pVoicing, 0}, {pLevel, 42}});
        prog("Cargo Hold", {{pSpace, 100}, {pFeedback, 55}, {pVoicing, 0}, {pDamp, 40}, {pWidth, 45}});
        // drums
        prog("Snare Locker", {{pSpace, 36}, {pFeedback, 42}, {pMix, 36}, {pDepth, 10}, {pKeep, 45}, {pWidth, 30}});
        prog("Drum Capsule", {{pSpace, 22}, {pFeedback, 34}, {pMix, 40}, {pGrit, 35}, {pKeep, 55}, {pDepth, 6}});
        prog("Ducked Hangar", {{pSpace, 80}, {pFeedback, 68}, {pMix, 55}, {pDuck, 70}, {pKeep, 40}, {pWidth, 65}, {pLevel, 68}});
        prog("Break Slapback", {{pSpace, 14}, {pFeedback, 12}, {pMix, 38}, {pDepth, 0}, {pGrit, 20}});
        prog("Dusty Loop Room", {{pSpace, 58}, {pFeedback, 46}, {pVoicing, 0}, {pGrit, 55}, {pNoise, 28}, {pDamp, 30}, {pLevel, 48}});
        // motion
        prog("Cold Chorus", {{pSpace, 6}, {pFeedback, 18}, {pDepth, 38}, {pRate, .8f}, {pMix, 50}, {pWidth, 70}});
        prog("Breathing Tank", {{pSpace, 48}, {pFeedback, 60}, {pDepth, 55}, {pRate, .12f}, {pWidth, 50}});
        prog("Seasick Cot", {{pSpace, 40}, {pFeedback, 35}, {pDepth, 92}, {pRate, 1.4f}, {pMix, 62}});
        prog("Vibrato Pod", {{pSpace, 4}, {pFeedback, 5}, {pDepth, 60}, {pRate, 5.2f}, {pMix, 100}});
        prog("Flicker Comb", {{pSpace, 2}, {pFeedback, 70}, {pDepth, 45}, {pRate, .25f}, {pMix, 48}, {pWidth, 30}});
        prog("Alarm Ripple", {{pSpace, 34}, {pFeedback, 40}, {pDepth, 40}, {pRate, 18}, {pMix, 46}, {pLevel, 48}});
        prog("Quarter Tide", {{pSpace, 70}, {pFeedback, 56}, {pDepth, 48}, {pSync, 4}, {pWidth, 55}});
        prog("Eighth Shiver", {{pSpace, 24}, {pFeedback, 52}, {pDepth, 36}, {pSync, 6}, {pWidth, 45}, {pLevel, 50}});
        // ringing
        prog("Metal Lullaby", {{pSpace, 18}, {pFeedback, 80}, {pDepth, 10}, {pRate, .1f}, {pMix, 46}, {pWidth, 50}, {pLevel, 48}});
        prog("Pipe Organ Frost", {{pSpace, 3}, {pFeedback, 84}, {pDepth, 4}, {pMix, 45}, {pKeep, 30}, {pLevel, 48}});
        prog("Hull Drone", {{pSpace, 88}, {pFeedback, 84}, {pDepth, 24}, {pRate, .08f}, {pMix, 50}, {pVoicing, 0}, {pWidth, 60}, {pLevel, 45}});
        prog("Orbit Decay", {{pSpace, 66}, {pFeedback, 83}, {pDepth, 30}, {pRate, .5f}, {pDamp, 20}, {pWidth, 70}});
        prog("Send: Cold Room", {{pMix, 100}, {pSpace, 50}, {pFeedback, 58}, {pWidth, 60}, {pKeep, 30}});
        // bent
        prog("Bent: Loose Legs", {{bBend, 1}, {bLift, 80}, {bOrder, 25}, {pSpace, 60}, {pFeedback, 62}, {pWidth, 70}});
        prog("Bent: Flat Battery", {{bBend, 1}, {bStarve, 75}, {bDrift, 30}, {pSpace, 52}, {pFeedback, 55}, {pDepth, 12}});
        prog("Bent: Leaky Pod", {{bBend, 1}, {bLeak, 70}, {bWhine, 40}, {pSpace, 74}, {pFeedback, 70}, {pVoicing, 0}});
        prog("Bent: Backwards Bias", {{bBend, 1}, {bLoop, 1}, {bOrder, 70}, {bDrift, 45}, {pSpace, 28}, {pFeedback, 76}, {pWidth, 40}});
        prog("Bent: Short Circuit", {{bBend, 1}, {bLoop, 2}, {bWhine, 22}, {pSpace, 10}, {pFeedback, 82}, {pDepth, 30}, {pRate, .3f}});
    }
};
GC_PLUGIN_ENTRY(Cryoz)
