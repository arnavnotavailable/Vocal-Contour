// Vocal Contour engine: pitch tracking (YIN), contour cleanup, reference planning and a
// streaming TD-PSOLA retuner. No JUCE dependencies so it can be tested on its own.
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <limits>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace vc {

constexpr double kHop = 0.01; // seconds per pitch frame
const float kNaN = std::numeric_limits<float>::quiet_NaN();
inline bool isnan_(float v) { return std::isnan(v); }
inline float mToF(float m) { return 440.0f * std::pow(2.0f, (m - 69.0f) / 12.0f); }
inline float fToM(float f) { return 69.0f + 12.0f * std::log2(f / 440.0f); }

inline float medianInPlace(float* a, int n)
{
    if (n <= 0) return kNaN;
    for (int i = 1; i < n; ++i) {
        float v = a[i];
        int j = i - 1;
        while (j >= 0 && a[j] > v) { a[j + 1] = a[j]; --j; }
        a[j + 1] = v;
    }
    return (n & 1) ? a[n / 2] : 0.5f * (a[n / 2 - 1] + a[n / 2]);
}

// ---------- contour helpers (frames at kHop, NaN = unvoiced) ----------

inline void despike(const float* in, float* out, int n, int half)
{
    if (half < 1) { std::copy(in, in + n, out); return; }
    half = std::min(half, 60);
    float win[128];
    for (int i = 0; i < n; ++i) {
        if (isnan_(in[i])) { out[i] = kNaN; continue; }
        int m = 0;
        for (int j = std::max(0, i - half); j <= std::min(n - 1, i + half); ++j)
            if (!isnan_(in[j])) win[m++] = in[j];
        out[i] = medianInPlace(win, m);
    }
}

inline void slewLimit(const float* in, float* out, int n, float maxStep)
{
    std::vector<float> f(in, in + n), b(in, in + n);
    int i = 0;
    while (i < n) {
        if (isnan_(in[i])) { ++i; continue; }
        int j = i;
        while (j < n && !isnan_(in[j])) ++j;
        for (int k = i + 1; k < j; ++k) f[k] = f[k - 1] + std::max(-maxStep, std::min(maxStep, in[k] - f[k - 1]));
        for (int k = j - 2; k >= i; --k) b[k] = b[k + 1] + std::max(-maxStep, std::min(maxStep, in[k] - b[k + 1]));
        i = j;
    }
    for (int k = 0; k < n; ++k) out[k] = isnan_(in[k]) ? kNaN : 0.5f * (f[k] + b[k]);
}

inline void gaussianSmooth(const float* in, float* out, int n, float sigma)
{
    if (sigma < 0.05f) { std::copy(in, in + n, out); return; }
    const int R = std::min(60, (int)std::ceil(3.0f * sigma));
    float ker[64];
    for (int k = 0; k <= R; ++k) ker[k] = std::exp(-(float)(k * k) / (2.0f * sigma * sigma));
    for (int i = 0; i < n; ++i) {
        if (isnan_(in[i])) { out[i] = kNaN; continue; }
        float sum = in[i] * ker[0], ws = ker[0];
        for (int k = 1; k <= R; ++k) {
            int j = i - k;
            if (j < 0 || isnan_(in[j])) break;
            sum += in[j] * ker[k]; ws += ker[k];
        }
        for (int k = 1; k <= R; ++k) {
            int j = i + k;
            if (j >= n || isnan_(in[j])) break;
            sum += in[j] * ker[k]; ws += ker[k];
        }
        out[i] = sum / ws;
    }
}

// Short gaps are interpolated; longer gaps are held from the nearest valid side for `hold`
// frames, then released over `release` frames. w is how much a value should be trusted.
inline void fillGaps(const float* in, float* vals, float* w, int n, int maxInterp, int hold, int release)
{
    for (int i = 0; i < n; ++i) { vals[i] = in[i]; w[i] = isnan_(in[i]) ? 0.0f : 1.0f; }
    int i = 0;
    while (i < n) {
        if (!isnan_(in[i])) { ++i; continue; }
        int j = i;
        while (j < n && isnan_(in[j])) ++j;
        const int len = j - i;
        const bool hasL = i > 0, hasR = j < n;
        if (hasL && hasR && len <= maxInterp) {
            const float a = in[i - 1], b = in[j];
            for (int k = 0; k < len; ++k) { vals[i + k] = a + (b - a) * (float)(k + 1) / (float)(len + 1); w[i + k] = 1.0f; }
        } else if (hold + release > 0) {
            for (int k = 0; k < len; ++k) {
                const int dl = hasL ? k : 1 << 30;
                const int dr = hasR ? len - 1 - k : 1 << 30;
                const int dist = std::min(dl, dr);
                if (dist >= hold + release) continue;
                const float wt = dist < hold ? 1.0f : std::max(0.0f, 1.0f - (float)(dist - hold + 1) / (float)(release + 1));
                if (wt <= 0.0f) continue;
                vals[i + k] = dl <= dr ? in[i - 1] : in[j];
                w[i + k] = wt;
            }
        }
        i = j;
    }
}

struct CleanScratch {
    std::vector<float> fixed, vals, w;
    void ensure(int n) { if ((int)fixed.size() < n) { fixed.resize(n); vals.resize(n); w.resize(n); } }
};

// Raw tracker output -> usable contour: octave repair, median, island removal, dropout bridging.
inline void cleanContour(const float* raw, float* out, int n, CleanScratch& s)
{
    s.ensure(n);
    float nb[16];
    for (int i = 0; i < n; ++i) {
        s.fixed[i] = raw[i];
        if (isnan_(raw[i])) continue;
        int m = 0;
        for (int j = std::max(0, i - 6); j <= std::min(n - 1, i + 6); ++j)
            if (j != i && !isnan_(raw[j])) nb[m++] = raw[j];
        if (m < 3) continue;
        const float med = medianInPlace(nb, m);
        if (std::fabs(raw[i] - med) > 5.0f) {
            const float cand = raw[i] + 12.0f * std::round((med - raw[i]) / 12.0f);
            s.fixed[i] = std::fabs(cand - med) < 3.0f ? cand : kNaN;
        }
    }
    despike(s.fixed.data(), out, n, 3);
    int i = 0;
    while (i < n) {
        if (isnan_(out[i])) { ++i; continue; }
        int j = i;
        while (j < n && !isnan_(out[j])) ++j;
        if (j - i < 4) for (int k = i; k < j; ++k) out[k] = kNaN;
        i = j;
    }
    fillGaps(out, s.vals.data(), s.w.data(), n, 5, 0, 0);
    for (int k = 0; k < n; ++k) out[k] = s.w[k] > 0.0f ? s.vals[k] : kNaN;
}

// ---------- pitch analyzer ----------

class PitchAnalyzer {
public:
    void prepare(double sr)
    {
        sr_ = sr;
        N_ = std::max(1, (int)std::lround(sr_ / 12000.0));
        const double sd = sr_ / N_;
        tauMin_ = std::max(2, (int)std::floor(sd / 1000.0));
        tauMax_ = (int)std::ceil(sd / 65.0);
        W_ = tauMax_;
        span_ = W_ + tauMax_;
        half_ = (int)std::ceil(0.0245 * sr_);
        segLen_ = 2 * half_ + 1;
        M_ = segLen_ / N_;
        xd_.assign(M_ + 4, 0.0f);
        d_.assign(tauMax_ + 3, 0.0f);
        dn_.assign(tauMax_ + 3, 0.0f);
        rmsHalf_ = std::max(8, (int)(0.015 * sr_));
    }
    int half() const { return half_; }
    int segLen() const { return segLen_; }

    float rms(const float* seg) const
    {
        double e = 0.0;
        int n = 0;
        for (int i = half_ - rmsHalf_; i <= half_ + rmsHalf_; ++i) { e += (double)seg[i] * seg[i]; ++n; }
        return (float)std::sqrt(e / n);
    }

    // seg: segLen() full-rate samples centred on the frame. Returns MIDI note or NaN.
    // `strict` additionally reports noisy, hiss-like frames (s, t, sh, f ...) through *noisy.
    float analyze(const float* seg, float gate, float* rmsOut = nullptr, bool* noisy = nullptr)
    {
        if (noisy) *noisy = false;
        const float r = rms(seg);
        if (rmsOut) *rmsOut = r;
        if (r < gate) return kNaN;
        float hf = 0.0f; // 2*(1-rho) of the signal at a short lag: ~0.2 for voiced vowels, >1 for hiss
        {
            const int L = std::max(1, (int)std::lround(sr_ / 16000.0));
            double e = 0.0, c = 0.0;
            for (int i = half_ - rmsHalf_; i <= half_ + rmsHalf_; ++i) { e += (double)seg[i] * seg[i]; c += (double)seg[i] * seg[i + L]; }
            hf = e > 1e-12 ? (float)(2.0 * (1.0 - c / e)) : 0.0f;
        }
        for (int k = 0; k < M_; ++k) {
            float s = 0.0f;
            const float* p = seg + k * N_;
            for (int j = 0; j < N_; ++j) s += p[j];
            xd_[k] = s / (float)N_;
        }
        const int start = (M_ - span_) / 2;
        if (start < 0) return kNaN;
        const float* x = xd_.data() + start;
        for (int tau = 1; tau <= tauMax_; ++tau) {
            float sum = 0.0f;
            for (int j = 0; j < W_; ++j) { const float df = x[j] - x[j + tau]; sum += df * df; }
            d_[tau] = sum;
        }
        dn_[0] = 1.0f;
        float run = 0.0f;
        for (int tau = 1; tau <= tauMax_; ++tau) {
            run += d_[tau];
            dn_[tau] = run > 0.0f ? d_[tau] * (float)tau / run : 1.0f;
        }
        int tau = -1;
        for (int t = tauMin_; t < tauMax_; ++t) {
            if (dn_[t] < 0.15f) {
                while (t + 1 < tauMax_ && dn_[t + 1] < dn_[t]) ++t;
                tau = t;
                break;
            }
        }
        if (tau < 0) {
            float m = 1e9f;
            for (int t = tauMin_; t <= tauMax_; ++t) if (dn_[t] < m) { m = dn_[t]; tau = t; }
        }
        if (tau < 0 || dn_[tau] > 0.25f) { if (noisy) *noisy = hf > 0.6f; return kNaN; }
        if (noisy) *noisy = hf > 1.0f || (hf > 0.5f && dn_[tau] > 0.12f);
        double tauR = tau;
        if (tau > 1 && tau < tauMax_) {
            const float s0 = dn_[tau - 1], s1 = dn_[tau], s2 = dn_[tau + 1];
            const float den = s0 + s2 - 2.0f * s1;
            if (den != 0.0f) tauR = tau + 0.5f * (s0 - s2) / den;
        }
        double tauFull = tauR * N_;
        if (N_ > 1) {
            const int W2 = std::max((int)std::lround(2.0 * tauFull), (int)std::lround(0.02 * sr_));
            const int lagLo = std::max(2, (int)std::floor(tauFull) - N_ - 1);
            const int lagHi = (int)std::ceil(tauFull) + N_ + 1;
            const int st = half_ - (W2 + (int)tauFull) / 2;
            if (st >= 0 && st + W2 + lagHi < segLen_) {
                double ds[64];
                const int nl = std::min(lagHi - lagLo + 1, 64);
                int best = 0;
                double bv = 1e300;
                for (int l = 0; l < nl; ++l) {
                    const int lag = lagLo + l;
                    double sum = 0.0;
                    for (int j = 0; j < W2; ++j) { const double df = (double)seg[st + j] - seg[st + j + lag]; sum += df * df; }
                    ds[l] = sum;
                    if (sum < bv) { bv = sum; best = l; }
                }
                if (best > 0 && best < nl - 1) {
                    const double s0 = ds[best - 1], s1 = ds[best], s2 = ds[best + 1];
                    const double den = s0 + s2 - 2.0 * s1;
                    tauFull = lagLo + best + (den != 0.0 ? 0.5 * (s0 - s2) / den : 0.0);
                }
            }
        }
        const double f0 = sr_ / tauFull;
        if (f0 < 65.0 || f0 > 1000.0) return kNaN;
        return fToM((float)f0);
    }

private:
    double sr_ = 44100.0;
    int N_ = 4, tauMin_ = 12, tauMax_ = 170, W_ = 170, span_ = 340, half_ = 1080, segLen_ = 2161, M_ = 540, rmsHalf_ = 661;
    std::vector<float> xd_, d_, dn_;
};

// Whole-file analysis for the reference vocal. Returns a cleaned contour at kHop.
inline std::vector<float> analyzeFile(const float* mono, size_t n, double sr,
                                      const std::function<void(float)>& progress,
                                      const std::atomic<bool>& cancel)
{
    PitchAnalyzer pa;
    pa.prepare(sr);
    const size_t nFrames = (size_t)((double)n / sr / kHop) + 1;
    std::vector<float> seg(pa.segLen()), rms(nFrames), raw(nFrames, kNaN);
    const int half = pa.half();
    auto fill = [&](size_t i) {
        const long long c = std::llround((double)i * kHop * sr);
        for (int k = 0; k < pa.segLen(); ++k) {
            const long long a = c - half + k;
            seg[k] = (a < 0 || a >= (long long)n) ? 0.0f : mono[a];
        }
    };
    for (size_t i = 0; i < nFrames; ++i) { fill(i); rms[i] = pa.rms(seg.data()); }
    std::vector<float> sorted(rms);
    std::sort(sorted.begin(), sorted.end());
    const float p95 = sorted[(size_t)(0.95 * (double)(sorted.size() - 1))];
    const float gate = std::max(1e-4f, 0.02f * p95);
    for (size_t i = 0; i < nFrames; ++i) {
        if (cancel.load()) return {};
        if (i % 200 == 0 && progress) progress((float)i / (float)nFrames);
        if (rms[i] < gate) continue;
        fill(i);
        raw[i] = pa.analyze(seg.data(), gate);
    }
    std::vector<float> out(nFrames);
    CleanScratch sc;
    cleanContour(raw.data(), out.data(), (int)nFrames, sc);
    if (progress) progress(1.0f);
    return out;
}

// What the realtime thread needs from the reference, rebuilt when its settings change.
struct RefPlan {
    int n = 0;
    std::vector<float> smooth; // display: glitch-filtered and smoothed
    std::vector<float> vals;   // smoothed + bridged/held values
    std::vector<float> w;      // trust weight 0..1
};

inline std::shared_ptr<RefPlan> buildPlan(const std::vector<float>& refClean, float smoothMs, float glitchMs, float holdMs)
{
    auto p = std::make_shared<RefPlan>();
    const int n = (int)refClean.size();
    p->n = n;
    std::vector<float> r(refClean), tmp(n);
    const float fm = (float)(kHop * 1000.0);
    if (glitchMs > 0.0f && n > 0) {
        despike(refClean.data(), tmp.data(), n, (int)std::lround(glitchMs / fm));
        slewLimit(tmp.data(), r.data(), n, 1.5f);
    }
    p->smooth.assign(n, kNaN);
    gaussianSmooth(r.data(), p->smooth.data(), n, smoothMs / fm);
    p->vals.assign(n, kNaN);
    p->w.assign(n, 0.0f);
    fillGaps(p->smooth.data(), p->vals.data(), p->w.data(), n, 25, (int)std::lround(holdMs / fm), 15);
    return p;
}

// ---------- realtime engine ----------

class Engine {
public:
    struct Params {
        float strength = 1.0f;   // 0..1
        float smoothMs = 40.0f;
        float glitchMs = 80.0f;
        float holdMs = 600.0f;
        float offsetMs = 0.0f;   // reference starts this long after the project start
        bool keepOctave = false;
        float regionFadeMs = 200.0f; // how long the match slides in/out around a region
        float formant = 1.0f;    // 1 = vocal tone stays put when pitch moves, 0 = tone follows the pitch
        float humanize = 0.0f;   // 0..1 share of the target's own vibrato/drift kept on top of the reference
        bool bypassConsonants = true; // leave hiss-like consonants (s, t, sh, f) untouched
    };
    // A manually chosen stretch of the project timeline with its own match amount.
    struct Region { double startSec = 0.0, endSec = 0.0; float pct = 0.0f; /* 0..1 */ };
    struct RefInfo {
        std::shared_ptr<const std::vector<float>> clean; // cleaned contour
        std::shared_ptr<const RefPlan> plan;
        double seconds = 0.0;
    };

    ~Engine() { cancel_ = true; if (worker_.joinable()) worker_.join(); }

    // ---- setup (message thread) ----
    void prepare(double sr, int numChannels)
    {
        sr_ = sr;
        nCh_ = std::max(1, std::min(2, numChannels));
        pa_.prepare(sr);
        hopS_ = kHop * sr;
        latency_ = (int)std::ceil(0.21 * sr);
        for (int c = 0; c < 2; ++c) { inRing_[c].assign(kRing, 0.0f); acc_[c].assign(kRing, 0.0f); }
        monoRing_.assign(kRing, 0.0f);
        ysRing_.assign(kRing, 0.0f);
        wsum_.assign(kRing, 0.0f);
        seg_.assign(pa_.segLen(), 0.0f);
        rejF_.assign(kFR, 0);
        rawF_.assign(kFR, kNaN); cleanF_.assign(kFR, kNaN); desF_.assign(kFR, kNaN); outF_.assign(kFR, kNaN);
        cleanWin_.assign(kCleanWin, kNaN); cleanOut_.assign(kCleanWin, kNaN);
        scratch_.ensure(kCleanWin);
        hw_ = std::max(0, (int)std::lround(sr / 8000.0));
        L_ = 2 * hw_ + 1;
        nccStep_ = std::max(1, (int)std::lround(sr / 11025.0));
        ramp_ = std::max(16, (int)std::lround(0.006 * sr));
        absIn_ = 0; ysSum_ = 0.0;
        running_ = false;
        outValidFrom_ = 0; outReadAbs_ = 0;
        for (auto& h : histFrame_) h.store(-1);
    }
    int latencySamples() const { return latency_; }

    void setParams(const Params& p)
    {
        strength_.store(p.strength);
        offsetMs_.store(p.offsetMs);
        keepOctave_.store(p.keepOctave);
        regionFadeMs_.store(p.regionFadeMs);
        formant_.store(p.formant);
        humanize_.store(p.humanize);
        bypassCons_.store(p.bypassConsonants);
        bool replan = false;
        {
            std::lock_guard<std::mutex> lk(refMutex_);
            if (p.smoothMs != planSmooth_ || p.glitchMs != planGlitch_ || p.holdMs != planHold_) {
                planSmooth_ = p.smoothMs; planGlitch_ = p.glitchMs; planHold_ = p.holdMs;
                replan = true;
            }
        }
        if (replan) rebuildPlan();
    }

    // Message thread. Replaces the list of manual regions.
    void setRegions(const std::vector<Region>& r)
    {
        auto fresh = std::make_shared<const std::vector<Region>>(r);
        std::lock_guard<std::mutex> lk(planMutex_);
        regionTrash_[regionTrashIdx_++ & 3] = regionsPending_; // keep the old list alive off the audio thread
        regionsPending_ = std::move(fresh);
    }

    // Starts analysing a reference vocal on a worker thread. `done(true)` is called when finished.
    void loadReferenceAsync(std::vector<float> mono, double fileSr, std::function<void(bool)> done)
    {
        cancel_ = true;
        if (worker_.joinable()) worker_.join();
        cancel_ = false;
        refProgress_ = 0.0f;
        refBusy_ = true;
        worker_ = std::thread([this, m = std::move(mono), fileSr, done]() {
            auto contour = analyzeFile(m.data(), m.size(), fileSr,
                                       [this](float p) { refProgress_.store(p); }, cancel_);
            const bool ok = !contour.empty() && !cancel_.load();
            if (ok) {
                {
                    std::lock_guard<std::mutex> lk(refMutex_);
                    refClean_ = std::make_shared<const std::vector<float>>(std::move(contour));
                    refSeconds_ = (double)m.size() / fileSr;
                }
                rebuildPlan();
            }
            refBusy_ = false;
            if (done) done(ok);
        });
    }
    float referenceProgress() const { return refProgress_.load(); }
    bool referenceBusy() const { return refBusy_.load(); }
    RefInfo referenceInfo() const
    {
        std::lock_guard<std::mutex> lk(refMutex_);
        RefInfo i;
        i.clean = refClean_;
        i.plan = planPublished_;
        i.seconds = refSeconds_;
        return i;
    }

    // ---- realtime ----
    void process(float* const* io, int nCh, int n, bool playing, bool hasPos, int64_t pos)
    {
        if (planMutex_.try_lock()) {
            planLocal_ = planPending_;
            if (regionsLocal_ != regionsPending_) regionsLocal_ = regionsPending_;
            planMutex_.unlock();
        }
        const bool wantRun = playing && hasPos;
        if (wantRun) {
            const int64_t nb = pos - absIn_;
            if (!running_ || nb != base_) enterRun(nb);
        } else {
            if (running_) leaveRun();
            if (hasPos) lastProj_.store(pos); // follow the cursor while stopped
        }
        for (int i = 0; i < n; ++i) {
            const int64_t a = absIn_ + i;
            const size_t k = (size_t)a & kMask;
            float mono = 0.0f;
            for (int c = 0; c < nCh_; ++c) {
                const float v = io[std::min(c, nCh - 1)][i];
                inRing_[c][k] = v;
                mono += v;
            }
            mono /= (float)nCh_;
            monoRing_[k] = mono;
            ysSum_ += mono;
            if (a - L_ >= 0) ysSum_ -= monoRing_[(size_t)(a - L_) & kMask];
            if (a >= L_ - 1) ysRing_[(size_t)(a - hw_) & kMask] = (float)(ysSum_ / L_);
        }
        absIn_ += n;
        const float strength = strength_.load();
        if (running_) {
            lastProj_.store(base_ + absIn_ - n);
            advance();
        }
        const bool anyRegion = regionsLocal_ && !regionsLocal_->empty();
        const bool wet = running_ && planLocal_ && (strength > 0.001f || anyRegion);
        const int64_t t0 = absIn_ - n - latency_;
        for (int i = 0; i < n; ++i) {
            const int64_t t = t0 + i;
            if (t < outValidFrom_) {
                for (int c = 0; c < nCh; ++c) io[c][i] = 0.0f;
                continue;
            }
            const size_t k = (size_t)t & kMask;
            float m = 0.0f, ws = 0.0f;
            if (wet) { ws = wsum_[k]; if (ws >= 1e-4f) m = maskAt(t); }
            const float inv = 1.0f / std::max(ws, 0.25f);
            for (int c = 0; c < nCh; ++c) {
                const int cc = std::min(c, nCh_ - 1);
                const float dry = inRing_[cc][k];
                io[c][i] = (m > 0.0f) ? m * acc_[cc][k] * inv + (1.0f - m) * dry : dry;
            }
            if (running_) { wsum_[k] = 0.0f; for (int c = 0; c < nCh_; ++c) acc_[c][k] = 0.0f; }
        }
        outReadAbs_ = t0 + n;
    }

    // ---- GUI side (any thread) ----
    int64_t lastProjectSample() const { return lastProj_.load(); }
    bool running() const { return running_; }
    double sampleRate() const { return sr_; }
    // history of what the engine heard and produced, indexed by project frame
    bool history(int32_t frame, float& tgt, float& out) const
    {
        const size_t i = (size_t)frame & (kHist - 1);
        if (histFrame_[i].load(std::memory_order_acquire) != frame) return false;
        tgt = histTgt_[i].load(std::memory_order_relaxed);
        out = histOut_[i].load(std::memory_order_relaxed);
        return true;
    }

private:
    static constexpr size_t kRing = 1 << 18;
    static constexpr size_t kMask = kRing - 1;
    static constexpr int kFR = 4096;
    static constexpr int kHist = 2048;
    static constexpr int kCleanLeft = 10, kCleanRight = 5, kCleanWin = 16;
    static constexpr int kSmoothRight = 4;
    static constexpr int kMarkRing = 8192;

    struct Range { int64_t c0 = 0, c1 = 0; };

    // -- rebuild --
    void rebuildPlan()
    {
        std::shared_ptr<const std::vector<float>> c;
        float sm, gl, ho;
        {
            std::lock_guard<std::mutex> lk(refMutex_);
            c = refClean_;
            sm = planSmooth_; gl = planGlitch_; ho = planHold_;
        }
        if (!c) return;
        std::shared_ptr<const RefPlan> p = buildPlan(*c, std::max(0.0f, sm), std::max(0.0f, gl), std::max(0.0f, ho));
        {
            std::lock_guard<std::mutex> lk(refMutex_);
            planPublished_ = p;
            trash_[trashIdx_++ & 3] = p; // keeps plans alive so the audio thread never frees one
        }
        {
            std::lock_guard<std::mutex> lk(planMutex_);
            planPending_ = p;
        }
    }

    // -- state --
    void enterRun(int64_t newBase)
    {
        base_ = newBase;
        running_ = true;
        resetAbs_ = absIn_;
        outValidFrom_ = absIn_;
        std::fill(wsum_.begin(), wsum_.end(), 0.0f);
        for (int c = 0; c < 2; ++c) std::fill(acc_[c].begin(), acc_[c].end(), 0.0f);
        nextFrame_ = 0; cleanedEnd_ = 0; desEnd_ = 0; smoothEnd_ = 0;
        peakEnv_ = 0.0f;
        segOpen_ = false; segClosed_ = false; synthActive_ = false; marksDone_ = false;
        scanFrame_ = 0; nRanges_ = 0;
        octCount_ = 0; octShift_ = 0.0f;
    }
    void leaveRun()
    {
        running_ = false;
        outValidFrom_ = absIn_;
    }

    int64_t frameCenter(int64_t i) const { return resetAbs_ + (int64_t)std::llround((double)i * hopS_); }
    float cleanAt(int64_t i) const { return cleanF_[(size_t)i % kFR]; }
    float monoAt(int64_t a) const { return (a < resetAbs_ || a >= absIn_) ? 0.0f : monoRing_[(size_t)a & kMask]; }

    // -- pipeline --
    void advance()
    {
        const int half = pa_.half();
        // 1. pitch frames
        for (;;) {
            const int64_t c = frameCenter(nextFrame_);
            if (absIn_ < c + half + 1) break;
            for (int k = 0; k < pa_.segLen(); ++k) seg_[k] = monoAt(c - half + k);
            float r = 0.0f;
            const float gate = std::max(1e-4f, 0.02f * peakEnv_);
            bool noisy = false;
            float m = pa_.analyze(seg_.data(), gate, &r, &noisy);
            if (r == 0.0f) r = pa_.rms(seg_.data());
            peakEnv_ = std::max(r, peakEnv_ * 0.9990f);
            const bool rej = noisy && bypassCons_.load();
            if (rej) m = kNaN;
            rejF_[(size_t)nextFrame_ % kFR] = rej ? 1 : 0;
            rawF_[(size_t)nextFrame_ % kFR] = m;
            ++nextFrame_;
            const int64_t k = nextFrame_ - 1 - kCleanRight;
            if (k >= 0) cleanFrame(k);
        }
        // 2. marks and synthesis (alternate until no more progress)
        for (int guard = 0; guard < 64; ++guard) {
            const int64_t before = progressCounter_;
            advanceMarks();
            advanceSynth();
            if (progressCounter_ == before) break;
        }
    }

    // number of cleaned frames the humanize trend looks ahead (adds to the latency)
    static constexpr int kHumanLook = 6;

    // a frame belongs to a hiss-like consonant when it and its neighbours form a run of >= 3 rejected frames
    bool inHissRun(int64_t k) const
    {
        if (!rejF_[(size_t)k % kFR]) return false;
        int run = 1;
        for (int d = 1; d <= 5 && k - d >= 0 && rejF_[(size_t)(k - d) % kFR]; ++d) ++run;
        for (int d = 1; d <= kCleanRight && k + d < nextFrame_ && rejF_[(size_t)(k + d) % kFR]; ++d) ++run;
        return run >= 3;
    }

    // The target's own fast pitch movement (vibrato, scoops, jitter) around its local trend, in semitones.
    // The trend is an edge-preserving average (bilateral): it averages across a vibrato cycle, but
    // does not smear across note changes, so a new note never shows up as "movement".
    static constexpr int kHumanBack = 18;
    float humanDeviation(int64_t kd, float td) const
    {
        float vals[kHumanBack + kHumanLook + 1];
        int n = 0;
        vals[n++] = td;
        for (int d = 1; d <= kHumanBack && kd - d >= 0; ++d) {
            const float v = cleanAt(kd - d);
            if (isnan_(v)) break;
            vals[n++] = v;
        }
        const int left = n;
        for (int d = 1; d <= kHumanLook && kd + d < cleanedEnd_; ++d) {
            const float v = cleanAt(kd + d);
            if (isnan_(v)) break;
            vals[n++] = v;
        }
        if (n < 5) return 0.0f;
        (void)left;
        double sw = 0.0, sv = 0.0;
        for (int i = 0; i < n; ++i) {
            const float dv = vals[i] - td;
            const double w = std::exp(-0.5 * (double)(dv * dv) / (0.6 * 0.6));
            sw += w; sv += w * vals[i];
        }
        const float trend = (float)(sv / sw);
        // the cleaning and smoothing stages downstream take off roughly half of fast movement, so make that up here
        float dev = 1.5f * std::tanh(1.8f * (td - trend) / 1.5f);
        return dev * std::min(1.0f, (float)(n - 1) / (float)kHumanBack);
    }

    void cleanFrame(int64_t k)
    {
        for (int w = 0; w < kCleanWin; ++w) {
            const int64_t f = k - kCleanLeft + w;
            cleanWin_[w] = (f < 0 || f >= nextFrame_) ? kNaN : rawF_[(size_t)f % kFR];
        }
        cleanContour(cleanWin_.data(), cleanOut_.data(), kCleanWin, scratch_);
        float t = cleanOut_[kCleanLeft];
        if (!isnan_(t) && bypassCons_.load() && inHissRun(k)) t = kNaN;
        cleanF_[(size_t)k % kFR] = t;
        cleanedEnd_ = k + 1;
        ++progressCounter_;

        // everything below works on frame kd, which trails by kHumanLook so the humanize trend can look ahead
        const int64_t kd = k - kHumanLook;
        if (kd < 0) return;
        const float td = cleanAt(kd);

        // desired pitch: the reference, plus a share of the target's own movement
        float v = td;
        if (!isnan_(td) && planLocal_) {
            const double projSamp = (double)frameCenter(kd) + (double)base_ - (double)offsetMs_.load() * 0.001 * sr_;
            const int j = (int)std::floor(projSamp / (sr_ * kHop) + 0.5);
            if (j >= 0 && j < planLocal_->n && planLocal_->w[j] > 0.0f) {
                const float wt = planLocal_->w[j];
                const float sm = planLocal_->smooth[j];
                if (wt >= 1.0f && !isnan_(sm)) trackOctave(sm - td);
                const float r = planLocal_->vals[j] + (keepOctave_.load() ? octShift_ : 0.0f);
                v = td + wt * (r - td); // full-strength target; the Match amount is applied once, at the final blend
                const float h = humanize_.load();
                if (h > 0.0f) v += wt * h * humanDeviation(kd, td);
            }
        }
        desF_[(size_t)kd % kFR] = isnan_(td) ? kNaN : v;
        desEnd_ = kd + 1;

        // smooth frame q = kd - kSmoothRight
        const int64_t q = kd - kSmoothRight;
        if (q >= 0) {
            const float tq = cleanAt(q);
            float o = kNaN;
            if (!isnan_(tq)) {
                const float s = strengthAt((double)frameCenter(q) + (double)base_);
                // Gaussian over contiguous valid neighbours only
                float sum = desF_[(size_t)q % kFR], ws = 1.0f;
                for (int d = 1; d <= kSmoothRight; ++d) {
                    const int64_t f = q - d;
                    if (f < 0 || isnan_(desF_[(size_t)f % kFR])) break;
                    const float g = std::exp(-(float)(d * d) / 8.0f);
                    sum += desF_[(size_t)f % kFR] * g; ws += g;
                }
                for (int d = 1; d <= kSmoothRight; ++d) {
                    const int64_t f = q + d;
                    if (f >= desEnd_ || isnan_(desF_[(size_t)f % kFR])) break;
                    const float g = std::exp(-(float)(d * d) / 8.0f);
                    sum += desF_[(size_t)f % kFR] * g; ws += g;
                }
                o = (1.0f - s) * tq + s * (sum / ws);
            }
            outF_[(size_t)q % kFR] = o;
            smoothEnd_ = q + 1;
            // history for the display
            const int32_t pf = (int32_t)std::llround(((double)frameCenter(q) + (double)base_) / (sr_ * kHop));
            const size_t hi = (size_t)pf & (kHist - 1);
            histFrame_[hi].store(-1, std::memory_order_release);
            histTgt_[hi].store(tq, std::memory_order_relaxed);
            histOut_[hi].store(o, std::memory_order_relaxed);
            histFrame_[hi].store(pf, std::memory_order_release);
        }
    }

    // Match amount at a project sample position: the global Match value, slid towards each
    // region's own value (raised-cosine ramp outside its edges, full value inside it).
    float strengthAt(double projSamp) const
    {
        float st = strength_.load();
        if (!regionsLocal_) return st;
        const double t = projSamp / sr_;
        const double fade = (double)regionFadeMs_.load() * 0.001;
        for (const auto& r : *regionsLocal_) {
            double w = 0.0;
            if (t >= r.startSec && t <= r.endSec) w = 1.0;
            else {
                const double d = t < r.startSec ? r.startSec - t : t - r.endSec;
                if (fade > 0.0 && d < fade) w = 0.5 * (1.0 + std::cos(3.14159265358979 * d / fade));
            }
            if (w > 0.0) st += (float)w * (r.pct - st);
        }
        return st;
    }

    void trackOctave(float diff)
    {
        octDiffs_[octCount_++ % 256] = diff;
        if (octCount_ % 25 == 0) {
            float tmp[256];
            const int m = (int)std::min<int64_t>(octCount_, 256);
            for (int i = 0; i < m; ++i) tmp[i] = octDiffs_[i];
            octShift_ = -12.0f * std::round(medianInPlace(tmp, m) / 12.0f);
        }
    }

    // pitch (MIDI) of the cleaned target at sample s of the current segment
    float cleanMidiAt(double s, int64_t lastValid) const
    {
        double p = (s - (double)resetAbs_) / hopS_;
        p = std::min((double)lastValid, std::max((double)segA_, p));
        const int64_t i0 = (int64_t)std::floor(p), i1 = std::min(lastValid, i0 + 1);
        const float v0 = cleanAt(i0), v1 = cleanAt(i1);
        return v0 + (v1 - v0) * (float)(p - (double)i0);
    }
    float outMidiAt(double s, int64_t lastValid) const
    {
        double p = (s - (double)resetAbs_) / hopS_;
        p = std::min((double)lastValid, std::max((double)segA_, p));
        const int64_t i0 = (int64_t)std::floor(p), i1 = std::min(lastValid, i0 + 1);
        const float v0 = outF_[(size_t)i0 % kFR], v1 = outF_[(size_t)i1 % kFR];
        if (isnan_(v0)) return isnan_(v1) ? kNaN : v1;
        if (isnan_(v1)) return v0;
        return v0 + (v1 - v0) * (float)(p - (double)i0);
    }

    float ysAt(int64_t a) const { return (a < resetAbs_ || a >= absIn_) ? 0.0f : ysRing_[(size_t)a & kMask]; }
    float xAt(int64_t a) const { return monoAt(a); }
    int64_t markAt(int64_t i) const { return marks_[(size_t)i % kMarkRing]; }

    int64_t argmaxPol(int64_t lo, int64_t hi) const
    {
        int64_t best = lo;
        float bv = -1e30f;
        for (int64_t s = lo; s <= hi; ++s) {
            const float v = pol_ * ysAt(s);
            if (v > bv) { bv = v; best = s; }
        }
        return best;
    }

    void startSegment(int64_t a)
    {
        segA_ = a;
        segOpen_ = true; segClosed_ = false; marksDone_ = false; synthActive_ = false;
        segScanEnd_ = a;
        const int64_t s0 = std::max(resetAbs_, frameCenter(a) - (int64_t)(hopS_ * 0.5));
        const double T0 = sr_ / mToF(cleanAt(a));
        float mx = 0.0f, mn = 0.0f;
        const int64_t hi = std::min(absIn_ - 1, s0 + (int64_t)(3.0 * T0));
        for (int64_t s = s0; s <= hi; ++s) { const float v = ysAt(s); mx = std::max(mx, v); mn = std::min(mn, v); }
        pol_ = mx >= -mn ? 1.0f : -1.0f;
        const int64_t first = argmaxPol(s0, std::min(absIn_ - 1, s0 + (int64_t)std::llround(T0)));
        markCount_ = 0;
        marks_[(size_t)(markCount_++) % kMarkRing] = first;
        lastMark_ = first;
        ++progressCounter_;
    }

    bool findNextMark(int64_t last, double T, int64_t& m)
    {
        const double pred = (double)last + T;
        const int h = std::max(4, (int)std::llround(T / 2.0));
        m = (int64_t)std::llround(pred);
        const int64_t loC = std::max(last + (int64_t)std::llround(0.6 * T), (int64_t)std::llround(pred - 0.35 * T));
        const int64_t hiC = (int64_t)std::llround(pred + 0.35 * T);
        if (last - h >= resetAbs_ && hiC + h + 1 < absIn_ && loC < hiC) {
            const int step = nccStep_;
            double ta = 0.0;
            for (int k = -h; k <= h; k += step) { const double x = xAt(last + k); ta += x * x; }
            auto score = [&](int64_t c, int st) {
                double ab = 0.0, bb = 0.0;
                for (int k = -h; k <= h; k += st) {
                    const double x = xAt(last + k), y = xAt(c + k);
                    ab += x * y; bb += y * y;
                }
                const double denom = std::sqrt(ta * (double)st / (double)step * bb);
                return (denom > 1e-12 ? ab / denom : 0.0) - 0.15 * std::fabs((double)c - pred) / (0.35 * T);
            };
            int64_t bc = (int64_t)std::llround(pred);
            double bs = -1e30;
            for (int64_t c = loC; c <= hiC; c += step) {
                const double sc = score(c, step);
                if (sc > bs) { bs = sc; bc = c; }
            }
            if (step > 1) {
                int64_t fb = bc;
                double fs = -1e30;
                for (int64_t c = std::max(loC, bc - step); c <= std::min(hiC, bc + step); ++c) {
                    const double sc = score(c, 1);
                    if (sc > fs) { fs = sc; fb = c; }
                }
                bc = fb;
            }
            m = bc;
        }
        if (m <= last) m = (int64_t)std::llround(pred);
        return true;
    }

    void advanceMarks()
    {
        for (int guard = 0; guard < 4096; ++guard) {
            if (!segOpen_) {
                while (scanFrame_ < cleanedEnd_ && isnan_(cleanAt(scanFrame_))) ++scanFrame_;
                if (scanFrame_ >= cleanedEnd_) return;
                startSegment(scanFrame_);
            }
            // how far does the valid run extend?
            if (!segClosed_) {
                while (segScanEnd_ < cleanedEnd_ && !isnan_(cleanAt(segScanEnd_))) ++segScanEnd_;
                if (segScanEnd_ < cleanedEnd_) { segClosed_ = true; segB_ = segScanEnd_ - 1; ++progressCounter_; }
            }
            const int64_t lastValid = segClosed_ ? segB_ : segScanEnd_ - 1;
            if (segClosed_ && (segB_ - segA_) < 3) { // too short to retune
                segOpen_ = false; synthActive_ = false;
                scanFrame_ = segB_ + 1;
                ++progressCounter_;
                continue;
            }
            const double limit = segClosed_ ? ((double)frameCenter(segB_) + 0.5 * hopS_) : (double)frameCenter(lastValid);
            bool made = false;
            while (!marksDone_) {
                const double T = sr_ / mToF(cleanMidiAt((double)lastMark_, lastValid));
                const double pred = (double)lastMark_ + T;
                if (pred > limit) {
                    if (segClosed_) { marksDone_ = true; ++progressCounter_; }
                    break;
                }
                if (markCount_ - synthJ_ >= kMarkRing - 8 && synthActive_) break;
                int64_t m;
                findNextMark(lastMark_, T, m);
                marks_[(size_t)(markCount_++) % kMarkRing] = m;
                lastMark_ = m;
                made = true;
                ++progressCounter_;
            }
            (void)made;
            return;
        }
    }

    void advanceSynth()
    {
        if (!segOpen_) return;
        if (!synthActive_) {
            const bool enough = markCount_ >= 3 && ((segClosed_ ? segB_ : segScanEnd_ - 1) - segA_) >= 3;
            if (!enough) return;
            synthActive_ = true;
            synthJ_ = 0;
            synthS_ = (double)markAt(0);
            addRange((int64_t)std::llround(synthS_));
            ++progressCounter_;
        }
        for (int guard = 0; guard < 100000; ++guard) {
            const int64_t validDes = segClosed_ ? std::min(segB_, smoothEnd_ - 1) : smoothEnd_ - 1;
            // desired pitch must be known around s
            const double p = (synthS_ - (double)resetAbs_) / hopS_;
            const int64_t need = std::min(segClosed_ ? segB_ : (int64_t)1 << 60, (int64_t)std::floor(p) + 1);
            if (need > validDes) return;
            if (marksDone_ && synthS_ > (double)markAt(markCount_ - 1)) {
                closeRange((int64_t)std::llround(lastSynthC_));
                segOpen_ = false; synthActive_ = false;
                scanFrame_ = segB_ + 1;
                ++progressCounter_;
                return;
            }
            // nearest analysis mark
            int64_t j = synthJ_;
            while (j + 1 < markCount_ && std::fabs((double)markAt(j + 1) - synthS_) <= std::fabs((double)markAt(j) - synthS_)) ++j;
            if (j + 1 >= markCount_ && !marksDone_) return; // right neighbour not known yet
            synthJ_ = j;
            const int64_t a = markAt(j);
            int64_t left = j > 0 ? a - markAt(j - 1) : markAt(1) - markAt(0);
            int64_t right = j + 1 < markCount_ ? markAt(j + 1) - a : a - markAt(j - 1);
            left = std::max<int64_t>(8, std::min<int64_t>(left, 4000));
            right = std::max<int64_t>(8, std::min<int64_t>(right, 4000));
            const int64_t cs = (int64_t)std::llround(synthS_);
            float m = outMidiAt(synthS_, validDes);
            if (isnan_(m)) m = fToM((float)(sr_ / (double)right));
            const float f = std::min(2000.0f, std::max(40.0f, mToF(m)));
            const double synPeriod = sr_ / f;
            // formant control: 1 = the grain keeps its vocal tone, 0 = the tone is scaled with the pitch change
            double alpha = 1.0;
            const float fp = formant_.load();
            if (fp < 0.999f) {
                const double ratio = 0.5 * (double)(left + right) / synPeriod; // new pitch / old pitch
                alpha = std::min(2.0, std::max(0.5, std::pow(ratio, 1.0 - (double)fp)));
            }
            placeGrain(a, cs, (int)left, (int)right, alpha);
            lastSynthC_ = (double)cs;
            synthS_ += synPeriod;
            ++progressCounter_;
        }
    }

    void placeGrain(int64_t a, int64_t cs, int pL, int pR, double alpha = 1.0)
    {
        if (std::fabs(alpha - 1.0) > 1e-3) { placeGrainScaled(a, cs, pL, pR, alpha); return; }
        const float piL = 3.14159265358979f / (float)pL, piR = 3.14159265358979f / (float)pR;
        for (int n = -pL; n <= pR; ++n) {
            const int64_t idx = cs + n;
            if (idx < outReadAbs_) continue;
            const float w = n < 0 ? 0.5f * (1.0f + std::cos(piL * (float)(-n))) : 0.5f * (1.0f + std::cos(piR * (float)n));
            const size_t ki = (size_t)idx & kMask;
            wsum_[ki] += w;
            const int64_t src = a + n;
            if (src < resetAbs_ || src >= absIn_) continue;
            const size_t ks = (size_t)src & kMask;
            for (int c = 0; c < nCh_; ++c) acc_[c][ki] += inRing_[c][ks] * w;
        }
    }

    // Grain read at `alpha` times the speed: scales the spectral envelope (vocal tone) by alpha,
    // while the grain spacing set by the caller still decides the pitch.
    void placeGrainScaled(int64_t a, int64_t cs, int pL, int pR, double alpha)
    {
        const int oL = std::max(4, (int)std::lround((double)pL / alpha)), oR = std::max(4, (int)std::lround((double)pR / alpha));
        const float piL = 3.14159265358979f / (float)oL, piR = 3.14159265358979f / (float)oR;
        for (int n = -oL; n <= oR; ++n) {
            const int64_t idx = cs + n;
            if (idx < outReadAbs_) continue;
            const float w = n < 0 ? 0.5f * (1.0f + std::cos(piL * (float)(-n))) : 0.5f * (1.0f + std::cos(piR * (float)n));
            const size_t ki = (size_t)idx & kMask;
            wsum_[ki] += w;
            const double sp = (double)a + (double)n * alpha;
            const int64_t s0 = (int64_t)std::floor(sp);
            const float fr = (float)(sp - (double)s0);
            if (s0 < resetAbs_ || s0 + 1 >= absIn_) continue;
            const size_t k0 = (size_t)s0 & kMask, k1 = (size_t)(s0 + 1) & kMask;
            for (int c = 0; c < nCh_; ++c) acc_[c][ki] += (inRing_[c][k0] + (inRing_[c][k1] - inRing_[c][k0]) * fr) * w;
        }
    }

    // voiced-run coverage with short crossfades at the edges
    void addRange(int64_t c0)
    {
        ranges_[(size_t)(nRanges_ % 8)] = { c0, INT64_MAX };
        ++nRanges_;
    }
    void closeRange(int64_t c1)
    {
        if (nRanges_ > 0) ranges_[(size_t)((nRanges_ - 1) % 8)].c1 = c1;
    }
    float maskAt(int64_t t) const
    {
        float m = 0.0f;
        const int cnt = (int)std::min<int64_t>(nRanges_, 8);
        for (int i = 0; i < cnt; ++i) {
            const Range& r = ranges_[i];
            float v = 0.0f;
            if (t >= r.c0 && t <= r.c1) v = 1.0f;
            else if (t < r.c0 && t >= r.c0 - ramp_) v = 0.5f - 0.5f * std::cos(3.14159265f * (float)(t - (r.c0 - ramp_)) / (float)ramp_);
            else if (t > r.c1 && t <= r.c1 + ramp_) v = 0.5f + 0.5f * std::cos(3.14159265f * (float)(t - r.c1) / (float)ramp_);
            m = std::max(m, v);
        }
        return m;
    }

    // ---- members ----
    double sr_ = 44100.0, hopS_ = 441.0;
    int nCh_ = 2, latency_ = 5733, hw_ = 3, L_ = 7, nccStep_ = 4, ramp_ = 265;
    PitchAnalyzer pa_;
    std::vector<float> inRing_[2], acc_[2], monoRing_, ysRing_, wsum_, seg_;
    std::vector<float> rawF_, cleanF_, desF_, outF_, cleanWin_, cleanOut_;
    CleanScratch scratch_;
    int64_t absIn_ = 0, base_ = 0, resetAbs_ = 0, outValidFrom_ = 0, outReadAbs_ = 0;
    double ysSum_ = 0.0;
    bool running_ = false;
    std::atomic<int64_t> lastProj_{0};

    int64_t nextFrame_ = 0, cleanedEnd_ = 0, desEnd_ = 0, smoothEnd_ = 0, progressCounter_ = 0;
    float peakEnv_ = 0.0f;

    bool segOpen_ = false, segClosed_ = false, synthActive_ = false, marksDone_ = false;
    int64_t segA_ = 0, segB_ = 0, segScanEnd_ = 0, scanFrame_ = 0;
    float pol_ = 1.0f;
    int64_t marks_[kMarkRing];
    int64_t markCount_ = 0, lastMark_ = 0, synthJ_ = 0;
    double synthS_ = 0.0, lastSynthC_ = 0.0;
    Range ranges_[8];
    int64_t nRanges_ = 0;

    float octDiffs_[256];
    int64_t octCount_ = 0;
    float octShift_ = 0.0f;

    std::atomic<float> strength_{1.0f}, offsetMs_{0.0f}, regionFadeMs_{200.0f};
    std::atomic<float> formant_{1.0f}, humanize_{0.0f};
    std::atomic<bool> bypassCons_{true};
    std::vector<uint8_t> rejF_;
    std::shared_ptr<const std::vector<Region>> regionsPending_, regionsLocal_;
    std::shared_ptr<const std::vector<Region>> regionTrash_[4];
    unsigned regionTrashIdx_ = 0;
    std::atomic<bool> keepOctave_{false};
    float planSmooth_ = -1.0f, planGlitch_ = -1.0f, planHold_ = -1.0f;

    mutable std::mutex refMutex_;
    std::shared_ptr<const std::vector<float>> refClean_;
    std::shared_ptr<const RefPlan> planPublished_;
    std::shared_ptr<const RefPlan> trash_[4];
    int trashIdx_ = 0;
    double refSeconds_ = 0.0;
    std::mutex planMutex_;
    std::shared_ptr<const RefPlan> planPending_, planLocal_;
    std::thread worker_;
    std::atomic<bool> cancel_{false}, refBusy_{false};
    std::atomic<float> refProgress_{0.0f};

    std::atomic<int32_t> histFrame_[kHist];
    std::atomic<float> histTgt_[kHist], histOut_[kHist];
};

} // namespace vc
