#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>
#include <cstdio>
#include <vector>

namespace {

struct Note { float midi; double a, b; };

std::vector<float> synthVoice(double sr, double dur, const std::vector<Note>& notes,
                              const std::vector<float>& err, bool vib)
{
    const size_t len = (size_t) (sr * dur);
    std::vector<float> out(len, 0.0f);
    double ph[26] = { 0 };
    float w[26] = { 0 };
    const float forms[3][3] = { { 700, 120, 1.0f }, { 1220, 90, 0.7f }, { 2600, 160, 0.35f } };
    for (size_t i = 0; i < len; ++i)
    {
        const double t = (double) i / sr;
        float m = 0.0f, amp = 0.0f;
        bool active = false;
        for (size_t k = 0; k < notes.size(); ++k)
        {
            if (t >= notes[k].a && t <= notes[k].b)
            {
                amp = std::min({ 1.0f, (float) (t - notes[k].a) / 0.02f, (float) (notes[k].b - t) / 0.03f });
                m = notes[k].midi + (err.empty() ? 0.0f : err[k]);
                if (vib)
                {
                    const float ramp = std::min(1.0f, std::max(0.0f, (float) ((t - notes[k].a - 0.15) / 0.2)));
                    m += 0.32f * (float) std::sin(2.0 * 3.14159265 * 5.5 * t) * ramp
                       + 0.22f * (float) std::sin(2.0 * 3.14159265 * 0.45 * t);
                }
                active = true;
                break;
            }
        }
        if (!active) continue;
        const float f0 = vc::mToF(m);
        const int H = std::min(25, (int) (5000.0f / f0));
        if (i % 16 == 0)
        {
            for (int k = 1; k <= H; ++k)
            {
                const float f = (float) k * f0;
                float g = 0.05f;
                for (auto& F : forms) { const float x = (f - F[0]) / F[1]; g += F[2] / (1.0f + x * x); }
                w[k] = g / (float) k;
            }
        }
        float s = 0.0f;
        for (int k = 1; k <= H; ++k) { ph[k] += 2.0 * 3.14159265 * k * f0 / sr; s += w[k] * (float) std::sin(ph[k]); }
        out[i] = s * amp * 0.35f;
    }
    return out;
}

class MockPlayHead : public juce::AudioPlayHead
{
public:
    bool playing = true;
    int64_t samplePos = 0;

    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setIsPlaying(playing);
        info.setTimeInSamples(samplePos);
        return info;
    }
};

void savePng(juce::Component& comp, const juce::File& file)
{
    auto img = comp.createComponentSnapshot(comp.getLocalBounds(), true, 2.0f);
    juce::PNGImageFormat png;
    file.deleteFile();
    if (auto stream = file.createOutputStream())
        png.writeImageToStream(img, *stream);
}

class SnapshotDriver : private juce::Timer
{
public:
    SnapshotDriver(const juce::File& dir) : outDir(dir)
    {
        const double sr = 44100.0;
        const double dur = 6.2;
        const std::vector<Note> notes = {
            { 60, 0.15, 0.70 }, { 62, 0.78, 1.30 }, { 64, 1.38, 1.95 }, { 67, 2.03, 2.85 },
            { 65, 2.95, 3.50 }, { 64, 3.58, 4.10 }, { 62, 4.18, 4.75 }, { 60, 4.85, 5.95 }
        };
        const std::vector<float> err = { -0.55f, 0.60f, -0.75f, 0.40f, -0.55f, 0.70f, -0.45f, 0.50f };

        refAudio = synthVoice(sr, dur, notes, {}, false);
        tgtAudio = synthVoice(sr, dur, notes, err, true);

        tempWav = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("demo_reference.wav");
        juce::WavAudioFormat wav;
        tempWav.deleteFile();
        if (auto out = tempWav.createOutputStream())
        {
            std::unique_ptr<juce::AudioFormatWriter> writer(wav.createWriterFor(out.get(), sr, 1, 16, {}, 0));
            if (writer)
            {
                out.release();
                juce::AudioBuffer<float> buf(1, (int) refAudio.size());
                buf.copyFrom(0, 0, refAudio.data(), (int) refAudio.size());
                writer->writeFromAudioSampleBuffer(buf, 0, buf.getNumSamples());
            }
        }

        proc.prepareToPlay(sr, 512);
        ed.reset(proc.createEditor());
        ed->setBounds(0, 0, 1200, 820);
        proc.setDarkUi(true);
        startTimer(50);
    }

    ~SnapshotDriver() override
    {
        stopTimer();
        ed.reset();
        tempWav.deleteFile();
    }

private:
    void timerCallback() override
    {
        ++ticks;
        if (step == 0 && ticks >= 4)
        {
            savePng(*ed, outDir.getChildFile("ui-dark-empty.png"));
            proc.loadReference(tempWav);
            step = 1;
            ticks = 0;
        }
        else if (step == 1 && proc.referenceState() == VocalContourProcessor::RefReady)
        {
            // Verify preview does NOT play reference vocal before any main track audio is captured
            if (proc.togglePreviewPlay())
            {
                std::fprintf(stderr, "ERROR: togglePreviewPlay succeeded without captured main audio!\n");
                std::exit(1);
            }

            proc.setPlayHead(&ph);
            const double sr = 44100.0;
            const int block = 512;
            juce::AudioBuffer<float> buf(2, block);
            juce::MidiBuffer midi;
            const size_t streamN = (size_t) (sr * 3.8);
            for (size_t pos = 0; pos < streamN; pos += block)
            {
                const int n = (int) std::min<size_t>(block, streamN - pos);
                buf.setSize(2, n, false, false, true);
                for (int i = 0; i < n; ++i)
                {
                    const float s = tgtAudio[pos + i];
                    buf.setSample(0, i, s);
                    buf.setSample(1, i, s);
                }
                ph.samplePos = (int64_t) pos;
                proc.processBlock(buf, midi);
            }

            // Stop host and let one stopped audio block update hostPlaying = false (as in a live DAW)
            ph.playing = false;
            juce::AudioBuffer<float> pbuf(2, block);
            pbuf.clear();
            proc.processBlock(pbuf, midi);
            proc.rewindTimeline();
            if (!proc.togglePreviewPlay())
            {
                std::fprintf(stderr, "ERROR: togglePreviewPlay failed after target capture!\n");
                std::exit(1);
            }
            wetSamples.clear();
            for (int b = 0; b < 60; ++b)
            {
                pbuf.clear();
                proc.processBlock(pbuf, midi);
                for (int i = 0; i < block; ++i)
                    wetSamples.push_back(pbuf.getSample(0, i));
            }
            proc.stopPreview();
            if (auto* prm = dynamic_cast<juce::RangedAudioParameter*>(proc.apvts.getParameter("strength")))
                prm->setValueNotifyingHost(prm->convertTo0to1(0.0f));
            step = 11;
            ticks = 0;
        }
        else if (step == 11 && ticks >= 3)
        {
            const int block = 512;
            const double sr = 44100.0;
            juce::MidiBuffer midi;
            proc.rewindTimeline();
            if (!proc.togglePreviewPlay())
            {
                std::fprintf(stderr, "ERROR: togglePreviewPlay failed on dry pass!\n");
                std::exit(1);
            }
            double drySum = 0.0, diffSum = 0.0;
            size_t idx = 0;
            juce::AudioBuffer<float> pbuf(2, block);
            for (int b = 0; b < 60; ++b)
            {
                pbuf.clear();
                proc.processBlock(pbuf, midi);
                for (int i = 0; i < block; ++i, ++idx)
                {
                    const float s = pbuf.getSample(0, i);
                    drySum += std::abs(s);
                    if (idx < wetSamples.size()) diffSum += std::abs(wetSamples[idx] - s);
                }
            }
            proc.stopPreview();
            std::printf("Preview verification: drySum=%.2f, wetVsDryDiff=%.2f\n", drySum, diffSum);
            if (drySum < 1.0 || diffSum < 10.0)
            {
                std::fprintf(stderr, "ERROR: preview did not route through retune engine properly!\n");
                std::exit(1);
            }

            if (auto* prm = dynamic_cast<juce::RangedAudioParameter*>(proc.apvts.getParameter("strength")))
                prm->setValueNotifyingHost(prm->convertTo0to1(100.0f));

            step = 12;
            ticks = 0;
        }
        else if (step == 12 && ticks >= 3)
        {
            // Restore host playing state with 100% Match active for screenshots
            const double sr = 44100.0;
            const int block = 512;
            juce::MidiBuffer midi;
            ph.playing = true;
            juce::AudioBuffer<float> buf(2, block);
            const size_t streamN = (size_t) (sr * 3.8);
            for (size_t pos = 0; pos < streamN; pos += block)
            {
                const int n = (int) std::min<size_t>(block, streamN - pos);
                buf.setSize(2, n, false, false, true);
                for (int i = 0; i < n; ++i)
                {
                    const float s = tgtAudio[pos + i];
                    buf.setSample(0, i, s);
                    buf.setSample(1, i, s);
                }
                ph.samplePos = (int64_t) pos;
                proc.processBlock(buf, midi);
            }

            proc.setRegions({ { 1.35, 2.90, 0.75f } });
            proc.setDarkUi(true);
            step = 2;
            ticks = 0;
        }
        else if (step == 2 && ticks >= 10)
        {
            savePng(*ed, outDir.getChildFile("ui-dark-active.png"));
            proc.setDarkUi(false);
            step = 3;
            ticks = 0;
        }
        else if (step == 3 && ticks >= 14)
        {
            savePng(*ed, outDir.getChildFile("ui-light-active.png"));
            proc.setDarkUi(true);
            if (auto* prm = dynamic_cast<juce::RangedAudioParameter*>(proc.apvts.getParameter("strength")))
                prm->setValueNotifyingHost(prm->convertTo0to1(0.0f));
            step = 4;
            ticks = 0;
        }
        else if (step == 4 && ticks >= 14)
        {
            savePng(*ed, outDir.getChildFile("ui-dark-bypassed.png"));
            stopTimer();
            juce::MessageManager::getInstance()->stopDispatchLoop();
        }
    }

    juce::File outDir, tempWav;
    std::vector<float> refAudio, tgtAudio;
    VocalContourProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> ed;
    MockPlayHead ph;
    std::vector<float> wetSamples;
    int step = 0, ticks = 0;
};

} // namespace

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    const juce::File outDir = argc > 1 ? juce::File(argv[1]) : juce::File::getCurrentWorkingDirectory();
    outDir.createDirectory();

    SnapshotDriver driver(outDir);
    juce::MessageManager::getInstance()->runDispatchLoop();
    std::printf("Snapshots saved to %s\n", outDir.getFullPathName().toRawUTF8());
    return 0;
}
