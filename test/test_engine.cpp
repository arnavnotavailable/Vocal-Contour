// Native test for the Vocal Contour engine: streams a synthetic target through the realtime
// engine in host-sized blocks and checks pitch accuracy, alignment, edge behaviour and loop resets.
#include "../src/VocalContourEngine.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>

using namespace vc;

struct Note { float midi, a, b; };

static std::vector<float> voice(double sr, double dur, const std::function<bool(double, float&, float&)>& pitchAt)
{
    const size_t len = (size_t)(sr * dur);
    std::vector<float> out(len, 0.0f);
    double ph[26] = {0};
    float w[26] = {0};
    const float forms[3][3] = {{700, 120, 1.0f}, {1220, 90, 0.7f}, {2600, 160, 0.35f}};
    unsigned seed = 12345;
    for (size_t i = 0; i < len; ++i) {
        const double t = (double)i / sr;
        float m, amp;
        if (!pitchAt(t, m, amp)) continue;
        const float f0 = mToF(m);
        const int H = std::min(25, (int)(5000.0f / f0));
        if (i % 16 == 0) {
            for (int k = 1; k <= H; ++k) {
                const float f = k * f0;
                float g = 0.05f;
                for (auto& F : forms) { const float x = (f - F[0]) / F[1]; g += F[2] / (1.0f + x * x); }
                w[k] = g / (float)k;
            }
        }
        float s = 0.0f;
        for (int k = 1; k <= H; ++k) { ph[k] += 2.0 * M_PI * k * f0 / sr; s += w[k] * (float)std::sin(ph[k]); }
        seed = seed * 1664525u + 1013904223u;
        const float noise = ((float)(seed >> 8) / 16777216.0f - 0.5f) * 0.004f;
        out[i] = s * amp * 0.35f + noise * amp;
    }
    return out;
}

static std::vector<float> noteVoice(double sr, double dur, const std::vector<Note>& notes, const std::vector<float>& err, bool vib)
{
    return voice(sr, dur, [&](double t, float& m, float& amp) {
        for (size_t k = 0; k < notes.size(); ++k) {
            if (t >= notes[k].a && t <= notes[k].b) {
                amp = std::min({1.0f, (float)(t - notes[k].a) / 0.02f, (float)(notes[k].b - t) / 0.03f});
                m = notes[k].midi;
                if (!err.empty()) m += err[k];
                if (vib) {
                    const float ramp = std::min(1.0f, std::max(0.0f, (float)((t - notes[k].a - 0.15) / 0.2)));
                    m += 0.3f * (float)std::sin(2 * M_PI * 5.5 * t) * ramp + 0.25f * (float)std::sin(2 * M_PI * 0.45 * t);
                }
                return true;
            }
        }
        return false;
    });
}

static std::vector<float> contourOf(const std::vector<float>& x, double sr)
{
    std::atomic<bool> cancel{false};
    return analyzeFile(x.data(), x.size(), sr, nullptr, cancel);
}

static float medianAbsCents(const std::vector<float>& a, const std::vector<float>& b, size_t shiftFrames = 0)
{
    std::vector<float> d;
    for (size_t i = 0; i < a.size() && i + shiftFrames < b.size(); ++i)
        if (!isnan_(a[i]) && !isnan_(b[i + shiftFrames])) d.push_back(std::fabs(a[i] - b[i + shiftFrames]) * 100.0f);
    if (d.empty()) return -1.0f;
    std::sort(d.begin(), d.end());
    return d[d.size() / 2];
}

static std::vector<float> runEngine(Engine& e, const std::vector<float>& in, int block, int64_t startPos, bool playing = true)
{
    std::vector<float> out(in.size()), buf(block);
    for (size_t p = 0; p < in.size(); p += block) {
        const int n = (int)std::min<size_t>(block, in.size() - p);
        std::copy(in.begin() + p, in.begin() + p + n, buf.begin());
        float* ch[1] = {buf.data()};
        e.process(ch, 1, n, playing, true, startPos + (int64_t)p);
        std::copy(buf.begin(), buf.begin() + n, out.begin() + p);
    }
    return out;
}

int main()
{
    const double sr = 44100.0;
    const double dur = 6.3;
    std::vector<Note> notes = {{60, 0.15f, 0.7f}, {62, 0.78f, 1.3f}, {64, 1.38f, 1.95f}, {67, 2.03f, 2.85f},
                               {65, 2.95f, 3.5f}, {64, 3.58f, 4.1f}, {62, 4.18f, 4.75f}, {60, 4.85f, 5.95f}};
    std::vector<float> err = {-0.55f, 0.6f, -0.8f, 0.4f, -0.6f, 0.75f, -0.45f, 0.5f};
    auto ref = noteVoice(sr, dur, notes, {}, false);
    auto tgt = noteVoice(sr, dur, notes, err, true);

    Engine eng;
    eng.prepare(sr, 1);
    std::printf("latency %d samples (%.1f ms)\n", eng.latencySamples(), 1000.0 * eng.latencySamples() / sr);

    // reference analysis
    std::atomic<bool> done{false};
    auto t0 = std::chrono::steady_clock::now();
    eng.loadReferenceAsync(ref, sr, [&](bool) { done = true; });
    while (!done) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    std::printf("reference analysis %.0f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    auto refC = contourOf(ref, sr);
    auto tgtC = contourOf(tgt, sr);

    int failures = 0;
    auto check = [&](const char* name, bool ok, const char* detail) {
        std::printf("  [%s] %s %s\n", ok ? "ok" : "FAIL", name, detail);
        if (!ok) ++failures;
    };

    for (float strength : {1.0f, 0.5f, 0.0f}) {
        Engine e;
        e.prepare(sr, 1);
        std::atomic<bool> d2{false};
        e.loadReferenceAsync(ref, sr, [&](bool) { d2 = true; });
        while (!d2) std::this_thread::sleep_for(std::chrono::milliseconds(2));
        Engine::Params p;
        p.strength = strength;
        e.setParams(p);
        auto t1 = std::chrono::steady_clock::now();
        auto out = runEngine(e, tgt, 512, 0);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count();
        // remove latency, analyse
        const int lat = e.latencySamples();
        std::vector<float> aligned(out.begin() + lat, out.end());
        aligned.resize(tgt.size(), 0.0f);
        auto outC = contourOf(aligned, sr);
        float peak = 0.0f;
        bool nanFound = false;
        for (float v : out) { if (isnan_(v)) nanFound = true; peak = std::max(peak, std::fabs(v)); }
        const float vsRef = medianAbsCents(outC, refC), vsTgt = medianAbsCents(outC, tgtC);
        char det[200];
        std::snprintf(det, sizeof det, "strength %.1f: vs ref %.1f c, vs target %.1f c, peak %.2f, cpu %.0f ms for %.1f s (%.1f%%)",
                      strength, vsRef, vsTgt, peak, ms, dur, 100.0 * ms / (dur * 1000.0));
        std::printf("%s\n", det);
        check("no NaN", !nanFound, "");
        check("peak sane", peak < 1.0f, "");
        if (strength == 1.0f) check("100% lands on reference", vsRef >= 0 && vsRef < 8.0f, "");
        if (strength == 0.0f) check("0% leaves target alone", out.size() == tgt.size() && vsTgt >= 0 && vsTgt < 3.0f, "");
        if (strength == 0.5f) check("50% sits between", vsRef > 10.0f && vsRef < 50.0f, "");
    }

    // loop reset: play twice from position 0 with a jump in between
    {
        Engine e;
        e.prepare(sr, 1);
        std::atomic<bool> d2{false};
        e.loadReferenceAsync(ref, sr, [&](bool) { d2 = true; });
        while (!d2) std::this_thread::sleep_for(std::chrono::milliseconds(2));
        Engine::Params p;
        e.setParams(p);
        std::vector<float> doubled(tgt.begin(), tgt.begin() + (size_t)(sr * 3.0));
        auto first = runEngine(e, doubled, 480, 0);
        auto second = runEngine(e, tgt, 480, 0);
        const int lat = e.latencySamples();
        std::vector<float> al(second.begin() + lat, second.end());
        al.resize(tgt.size(), 0.0f);
        auto c = contourOf(al, sr);
        const float g = medianAbsCents(c, refC);
        char det[100];
        std::snprintf(det, sizeof det, "(%.1f c after seek back to start)", g);
        check("transport jump recovers", g >= 0 && g < 8.0f, det);
    }

    // edge hold: reference covers only 0.78 s .. 4.1 s; the target carries on
    {
        Engine e;
        e.prepare(sr, 1);
        std::vector<Note> shortNotes(notes.begin() + 1, notes.begin() + 6);
        auto ref2 = noteVoice(sr, dur, shortNotes, {}, false);
        std::atomic<bool> d2{false};
        e.loadReferenceAsync(ref2, sr, [&](bool) { d2 = true; });
        while (!d2) std::this_thread::sleep_for(std::chrono::milliseconds(2));
        Engine::Params p;
        p.holdMs = 600;
        e.setParams(p);
        auto out = runEngine(e, tgt, 512, 0);
        const int lat = e.latencySamples();
        std::vector<float> al(out.begin() + lat, out.end());
        al.resize(tgt.size(), 0.0f);
        auto c = contourOf(al, sr);
        // target starts at 0.15 s on 60 (error -0.55); the reference's first note is 62
        auto avg = [&](double t0, double t1) {
            double s = 0; int n = 0;
            for (size_t i = (size_t)(t0 / kHop); i < (size_t)(t1 / kHop) && i < c.size(); ++i) if (!isnan_(c[i])) { s += c[i]; ++n; }
            return n ? s / n : -1.0;
        };
        const double lead = avg(0.30, 0.65);   // before the reference starts: should hold 62 (first ref note)
        const double tail = avg(4.20, 4.60);   // after the reference ends: should hold 65.0.. last note is 64 (4.10 end)
        char det[160];
        std::snprintf(det, sizeof det, "(lead pitch %.2f, expected ~62; tail pitch %.2f, expected ~64)", lead, tail);
        check("lead-in starts on first reference note", std::fabs(lead - 62.0) < 0.6, det);
        check("tail holds last reference note", std::fabs(tail - 64.0) < 0.6, det);
    }

    // block size independence
    {
        std::vector<float> outs[3];
        int sizes[3] = {64, 512, 4096};
        for (int s = 0; s < 3; ++s) {
            Engine e;
            e.prepare(sr, 1);
            std::atomic<bool> d2{false};
            e.loadReferenceAsync(ref, sr, [&](bool) { d2 = true; });
            while (!d2) std::this_thread::sleep_for(std::chrono::milliseconds(2));
            Engine::Params p;
            e.setParams(p);
            outs[s] = runEngine(e, tgt, sizes[s], 0);
        }
        double diff = 0.0;
        for (size_t i = 0; i < outs[0].size(); ++i) diff = std::max(diff, (double)std::fabs(outs[0][i] - outs[2][i]));
        char det[80];
        std::snprintf(det, sizeof det, "(max sample difference %.5f)", diff);
        check("same result for 64 and 4096 sample blocks", diff < 0.01, det);
    }

    // manual regions: 100% globally, but 0% inside 2.0-3.0 s and 50% inside 4.2-4.7 s
    {
        Engine e;
        e.prepare(sr, 1);
        std::atomic<bool> d3{false};
        e.loadReferenceAsync(ref, sr, [&](bool) { d3 = true; });
        while (!d3) std::this_thread::sleep_for(std::chrono::milliseconds(2));
        Engine::Params p; p.strength = 1.0f; p.regionFadeMs = 200.0f;
        e.setParams(p);
        e.setRegions({{2.0, 3.0, 0.0f}, {4.2, 4.7, 0.5f}});
        auto out = runEngine(e, tgt, 512, 0);
        const int lat = e.latencySamples();
        std::vector<float> aligned(out.begin() + lat, out.end());
        aligned.resize(tgt.size(), 0.0f);
        auto oc = contourOf(aligned, sr);
        auto frameRange = [&](double a, double b) { return std::make_pair((size_t)(a / kHop), (size_t)(b / kHop)); };
        auto med = [&](const std::vector<float>& x, const std::vector<float>& y, double a, double b) {
            auto r = frameRange(a, b);
            std::vector<float> xs(x.begin() + r.first, x.begin() + std::min(r.second, x.size()));
            std::vector<float> ys(y.begin() + r.first, y.begin() + std::min(r.second, y.size()));
            return medianAbsCents(xs, ys);
        };
        const float inTgt = med(oc, tgtC, 2.15, 2.8), inRef = med(oc, refC, 2.15, 2.8);
        const float outRef = med(oc, refC, 0.2, 1.9), tailRef = med(oc, refC, 3.3, 4.0);
        const float half = med(oc, refC, 4.3, 4.65), halfT = med(oc, tgtC, 4.3, 4.65);
        char det[160];
        std::snprintf(det, sizeof det, "(in region: %.0f c from target, %.0f c from ref; outside: %.0f / %.0f c from ref; 50%%: %.0f c ref, %.0f c tgt)", inTgt, inRef, outRef, tailRef, half, halfT);
        check("0% region leaves target untouched", inTgt >= 0 && inTgt < 25.0f && inRef > 30.0f, det);
        check("outside regions still 100%", outRef >= 0 && outRef < 10.0f && tailRef >= 0 && tailRef < 10.0f, det);
        check("50% region lands between", half > 15.0f && halfT > 15.0f, det);
    }

    // ---- humanize: keep the target's own vibrato on top of the reference ----
    {
        std::vector<float> devAt; // median |out - ref| in cents for h = 0 and 1
        float dev[2] = {0, 0}, noteBias[2] = {0, 0};
        int idx = 0;
        for (float h : {0.0f, 1.0f}) {
            Engine e; e.prepare(sr, 1);
            std::atomic<bool> d{false};
            e.loadReferenceAsync(ref, sr, [&](bool) { d = true; });
            while (!d) std::this_thread::sleep_for(std::chrono::milliseconds(2));
            Engine::Params p; p.strength = 1.0f; p.humanize = h;
            e.setParams(p);
            auto out = runEngine(e, tgt, 512, 0);
            const int lat = e.latencySamples();
            std::vector<float> al(out.begin() + lat, out.end());
            al.resize(tgt.size(), 0.0f);
            auto oc = contourOf(al, sr);
            // steady parts of the longest notes
            std::vector<float> d1;
            double biasSum = 0; int biasN = 0;
            for (size_t k : {7u, 3u, 1u}) {
                const size_t f0 = (size_t)((notes[k].a + 0.25) / kHop), f1 = (size_t)((notes[k].b - 0.1) / kHop);
                double sum = 0; int n = 0;
                for (size_t f = f0; f < f1 && f < oc.size(); ++f)
                    if (!isnan_(oc[f]) && !isnan_(refC[f])) { d1.push_back(std::fabs(oc[f] - refC[f]) * 100.0f); sum += oc[f] - refC[f]; ++n; }
                if (n) { biasSum += std::fabs(sum / n) * 100.0; ++biasN; }
            }
            std::sort(d1.begin(), d1.end());
            dev[idx] = d1.empty() ? -1.0f : d1[d1.size() / 2];
            noteBias[idx] = biasN ? (float)(biasSum / biasN) : -1.0f;
            ++idx;
        }
        char det[160];
        std::snprintf(det, sizeof det, "(off: %.1f c from ref; on: %.1f c, note-level offset %.1f c)", dev[0], dev[1], noteBias[1]);
        check("humanize 0 stays on the reference", dev[0] >= 0 && dev[0] < 8.0f, det);
        check("humanize 100 keeps natural movement", dev[1] > 12.0f && dev[1] < 32.0f, det);
        check("humanize does not bring back the note errors", noteBias[1] >= 0 && noteBias[1] < 12.0f, det);
    }

    // ---- formant control: additive vowel with a resonance near 1 kHz ----
    {
        const double fdur = 2.4;
        auto vowel = [&](double f0) {
            std::vector<float> o((size_t)(sr * fdur), 0.0f);
            const int H = (int)(5000.0 / f0);
            for (size_t i = 0; i < o.size(); ++i) {
                const double t = (double)i / sr;
                const float amp = (float)std::min({1.0, t / 0.05, (fdur - t) / 0.05});
                double sum = 0.0;
                for (int k = 1; k <= H; ++k) {
                    const double fk = k * f0, x = (fk - 1000.0) / 280.0;
                    sum += (0.04 + std::exp(-0.5 * x * x)) / k * std::sin(2.0 * M_PI * fk * t);
                }
                o[i] = (float)(0.3 * sum) * amp;
            }
            return o;
        };
        const double fT = mToF(50.0f), fR = mToF(55.0f); // target is 5 semitones below the reference
        auto vt = vowel(fT), vr = vowel(fR);
        auto centroid = [&](const std::vector<float>& x, size_t a, size_t n) {
            double num = 0, den = 0;
            for (double f = 300.0; f <= 3200.0; f += 10.0) {
                double re = 0, im = 0;
                for (size_t i = 0; i < n; i += 2) {
                    const double w = 0.5 - 0.5 * std::cos(2.0 * M_PI * (double)i / (double)n);
                    const double ph = 2.0 * M_PI * f * (double)i / sr;
                    re += w * x[a + i] * std::cos(ph); im += w * x[a + i] * std::sin(ph);
                }
                const double mag = std::sqrt(re * re + im * im);
                num += f * mag; den += mag;
            }
            return num / den;
        };
        double c[3] = {0, 0, 0};
        int ci = 0;
        for (float fm : {1.0f, 0.5f, 0.0f}) {
            Engine e; e.prepare(sr, 1);
            std::atomic<bool> d{false};
            e.loadReferenceAsync(vr, sr, [&](bool) { d = true; });
            while (!d) std::this_thread::sleep_for(std::chrono::milliseconds(2));
            Engine::Params p; p.strength = 1.0f; p.formant = fm;
            e.setParams(p);
            auto out = runEngine(e, vt, 512, 0);
            const int lat = e.latencySamples();
            std::vector<float> al(out.begin() + lat, out.end());
            al.resize(vt.size(), 0.0f);
            c[ci++] = centroid(al, (size_t)(0.9 * sr), (size_t)(0.5 * sr));
        }
        const double ct = centroid(vt, (size_t)(0.9 * sr), (size_t)(0.5 * sr));
        char det[160];
        std::snprintf(det, sizeof det, "(target %.0f Hz, formant 100%%: %.0f, 50%%: %.0f, 0%%: %.0f)", ct, c[0], c[1], c[2]);
        check("formant 100% keeps the vocal tone", c[0] / ct > 0.93 && c[0] / ct < 1.08, det);
        check("formant 0% lets the tone follow the pitch", c[2] / c[0] > 1.12 && c[2] / c[0] < 1.6, det);
        check("formant 50% sits in between", c[1] > c[0] * 1.03 && c[1] < c[2] * 0.99, det);
    }

    // ---- hiss-like consonants are recognised, vowels are not ----
    {
        PitchAnalyzer pa; pa.prepare(sr);
        std::vector<float> seg(pa.segLen());
        int hissNoisy = 0, hissN = 0, vowelNoisy = 0, vowelN = 0;
        unsigned seed = 777;
        for (int rep = 0; rep < 60; ++rep) {
            float prev = 0.0f;
            for (auto& v : seg) { seed = seed * 1664525u + 1013904223u; const float n = ((float)(seed >> 8) / 16777216.0f - 0.5f) * 0.3f; v = n - prev; prev = n; }
            bool noisy = false; float r = 0;
            pa.analyze(seg.data(), 1e-4f, &r, &noisy);
            ++hissN; hissNoisy += noisy;
        }
        for (size_t f = 0; f < tgt.size() / 441; ++f) {
            const double tt = f * kHop;
            bool inNote = false;
            for (auto& nt : notes) if (tt > nt.a + 0.06 && tt < nt.b - 0.06) inNote = true;
            if (!inNote) continue;
            const long long c0 = (long long)(tt * sr);
            for (int k = 0; k < pa.segLen(); ++k) { const long long a = c0 - pa.half() + k; seg[k] = (a < 0 || a >= (long long)tgt.size()) ? 0.0f : tgt[a]; }
            bool noisy = false; float r = 0;
            pa.analyze(seg.data(), 1e-4f, &r, &noisy);
            ++vowelN; vowelNoisy += noisy;
        }
        char det[160];
        std::snprintf(det, sizeof det, "(hiss flagged %d/%d, vowel frames flagged %d/%d)", hissNoisy, hissN, vowelNoisy, vowelN);
        check("hiss is flagged", hissNoisy >= hissN * 9 / 10, det);
        check("vowels are never flagged", vowelNoisy == 0, det);

        // end to end: noise bursts between notes come through untouched when bypass is on
        std::vector<float> noisy = tgt;
        const double bursts[2][2] = {{0.705, 0.775}, {2.86, 2.94}};
        float prev = 0.0f;
        for (auto& b : bursts)
            for (size_t i = (size_t)(b[0] * sr); i < (size_t)(b[1] * sr); ++i) {
                seed = seed * 1664525u + 1013904223u;
                const float n = ((float)(seed >> 8) / 16777216.0f - 0.5f) * 0.3f;
                noisy[i] += n - prev; prev = n;
            }
        Engine e; e.prepare(sr, 1);
        std::atomic<bool> d{false};
        e.loadReferenceAsync(ref, sr, [&](bool) { d = true; });
        while (!d) std::this_thread::sleep_for(std::chrono::milliseconds(2));
        Engine::Params p; p.strength = 1.0f; p.bypassConsonants = true;
        e.setParams(p);
        auto out = runEngine(e, noisy, 512, 0);
        const int lat = e.latencySamples();
        double diff = 0, ref2 = 0;
        for (auto& b : bursts)
            for (size_t i = (size_t)((b[0] + 0.01) * sr); i < (size_t)((b[1] - 0.01) * sr); ++i) {
                const double o = out[i + lat], x = noisy[i];
                diff += (o - x) * (o - x); ref2 += x * x;
            }
        std::snprintf(det, sizeof det, "(burst difference %.1f%% of its energy)", 100.0 * diff / std::max(1e-12, ref2));
        check("noise bursts pass through unchanged", diff / std::max(1e-12, ref2) < 0.02, det);
    }

    std::printf(failures ? "\n%d FAILED\n" : "\nall checks passed\n", failures);
    return failures ? 1 : 0;
}
