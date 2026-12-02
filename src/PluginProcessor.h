#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <thread>
#include "VocalContourEngine.h"

class VocalContourProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    enum RefState { RefNone = 0, RefReading, RefAnalysing, RefReady, RefFailed };
    enum RefError { ErrNone = 0, ErrUnreadable, ErrTooShort, ErrNoPitch };

    VocalContourProcessor();
    ~VocalContourProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Vocal Contour"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // reference vocal
    void loadReference(const juce::File& file);
    juce::String referenceName() const { return refName; }
    juce::String referencePath() const { return refPath; }
    RefState referenceState() const { return (RefState) refState.load(); }
    RefError referenceError() const { return (RefError) refError.load(); }

    // manual regions (project time, seconds) with their own match amount
    using Region = vc::Engine::Region;
    std::vector<Region> getRegions() const { const juce::ScopedLock sl(regionLock); return regions; }
    void setRegions(std::vector<Region> r);

    // standalone retuned main-track preview transport when host is stopped
    bool togglePreviewPlay();
    void stopPreview();
    void rewindTimeline();
    void seekTimelineSeconds(double sec);
    bool isPreviewPlaying() const { return previewPlaying.load(); }
    bool isAnyPlaying() const { return hostPlaying.load() || previewPlaying.load(); }
    bool hasCapturedTarget() const { return captureValid.load(); }
    double currentTimelineSeconds() const;

    bool isDarkUi() const { return darkUi; }
    void setDarkUi(bool d) { darkUi = d; }

    juce::AudioProcessorValueTreeState apvts;
    vc::Engine engine;

    std::atomic<bool> hostPlaying { false };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void timerCallback() override;
    void pushParams();

    std::thread loader;
    std::atomic<int> refState { RefNone }, refError { ErrNone };
    juce::String refName, refPath;
    bool darkUi = true;
    mutable juce::CriticalSection regionLock;
    std::vector<Region> regions;
    bool prepared = false;

    std::vector<float> captureBuf[2];
    double captureSr = 0.0;
    int64_t captureMaxCap = 0;
    std::atomic<bool> captureValid { false };
    std::atomic<int64_t> captureMinSample { 0 }, captureMaxSample { 0 };
    std::atomic<bool> previewPlaying { false };
    std::atomic<int64_t> previewSample { 0 };
    std::atomic<bool> manualCursor { false };
    int64_t lastHostPos = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VocalContourProcessor)
};
