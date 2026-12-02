#include "PluginProcessor.h"
#include "PluginEditor.h"

using Param = juce::AudioParameterFloat;
using Attr = juce::AudioParameterFloatAttributes;

juce::AudioProcessorValueTreeState::ParameterLayout VocalContourProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add(std::make_unique<Param>(juce::ParameterID { "strength", 1 }, "Match",
                                  juce::NormalisableRange<float>(0.0f, 100.0f, 1.0f), 100.0f, Attr().withLabel("%")));
    l.add(std::make_unique<Param>(juce::ParameterID { "smooth", 1 }, "Smoothing",
                                  juce::NormalisableRange<float>(0.0f, 120.0f, 5.0f), 40.0f, Attr().withLabel("ms")));
    l.add(std::make_unique<Param>(juce::ParameterID { "glitch", 1 }, "Ignore glitches",
                                  juce::NormalisableRange<float>(0.0f, 200.0f, 10.0f), 80.0f, Attr().withLabel("ms")));
    l.add(std::make_unique<Param>(juce::ParameterID { "hold", 1 }, "Edge hold",
                                  juce::NormalisableRange<float>(0.0f, 2000.0f, 50.0f), 600.0f, Attr().withLabel("ms")));
    l.add(std::make_unique<Param>(juce::ParameterID { "fade", 1 }, "Region slide",
                                  juce::NormalisableRange<float>(0.0f, 1000.0f, 10.0f), 200.0f, Attr().withLabel("ms")));
    l.add(std::make_unique<Param>(juce::ParameterID { "offset", 1 }, "Reference start",
                                  juce::NormalisableRange<float>(0.0f, 600.0f, 0.01f, 0.5f), 0.0f, Attr().withLabel("s")));
    l.add(std::make_unique<Param>(juce::ParameterID { "nudge", 1 }, "Nudge",
                                  juce::NormalisableRange<float>(-500.0f, 500.0f, 1.0f), 0.0f, Attr().withLabel("ms")));
    l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { "octave", 1 }, "Keep octave", false));
    l.add(std::make_unique<Param>(juce::ParameterID { "formant", 1 }, "Formant preservation",
                                  juce::NormalisableRange<float>(0.0f, 100.0f, 1.0f), 100.0f, Attr().withLabel("%")));
    l.add(std::make_unique<Param>(juce::ParameterID { "human", 1 }, "Humanize",
                                  juce::NormalisableRange<float>(0.0f, 100.0f, 1.0f), 0.0f, Attr().withLabel("%")));
    l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { "consonants", 1 }, "Bypass unvoiced consonants", true));
    return l;
}

VocalContourProcessor::VocalContourProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "VocalContour", createLayout())
{
    engine.prepare(44100.0, 2);
    pushParams();
    startTimerHz(20);
}

VocalContourProcessor::~VocalContourProcessor()
{
    stopTimer();
    if (loader.joinable()) loader.join();
}

bool VocalContourProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto& in = layouts.getMainInputChannelSet();
    const auto& out = layouts.getMainOutputChannelSet();
    if (in != out) return false;
    return in == juce::AudioChannelSet::stereo() || in == juce::AudioChannelSet::mono();
}

void VocalContourProcessor::pushParams()
{
    vc::Engine::Params p;
    p.strength = apvts.getRawParameterValue("strength")->load() / 100.0f;
    p.smoothMs = apvts.getRawParameterValue("smooth")->load();
    p.glitchMs = apvts.getRawParameterValue("glitch")->load();
    p.holdMs = apvts.getRawParameterValue("hold")->load();
    p.offsetMs = apvts.getRawParameterValue("offset")->load() * 1000.0f + apvts.getRawParameterValue("nudge")->load();
    p.formant = apvts.getRawParameterValue("formant")->load() / 100.0f;
    p.humanize = apvts.getRawParameterValue("human")->load() / 100.0f;
    p.bypassConsonants = apvts.getRawParameterValue("consonants")->load() > 0.5f;
    p.regionFadeMs = apvts.getRawParameterValue("fade")->load();
    p.keepOctave = apvts.getRawParameterValue("octave")->load() > 0.5f;
    engine.setParams(p);
}

void VocalContourProcessor::timerCallback()
{
    pushParams();
}

void VocalContourProcessor::prepareToPlay(double sampleRate, int)
{
    engine.prepare(sampleRate, juce::jmax(1, getTotalNumInputChannels()));
    pushParams();
    setLatencySamples(engine.latencySamples());
    const double safeSr = juce::jmax(8000.0, sampleRate);
    if (captureBuf[0].empty() || std::abs(captureSr - safeSr) > 1.0)
    {
        const size_t capSamples = (size_t) std::ceil(180.0 * safeSr);
        captureBuf[0].assign(capSamples, 0.0f);
        captureBuf[1].assign(capSamples, 0.0f);
        captureSr = safeSr;
        captureMaxCap = (int64_t) capSamples;
        captureValid.store(false);
        captureMinSample.store(0);
        captureMaxSample.store(0);
    }
    prepared = true;
}

void VocalContourProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    bool playing = false, hasPos = false;
    int64_t pos = 0;
    if (auto* ph = getPlayHead())
    {
        if (auto info = ph->getPosition())
        {
            playing = info->getIsPlaying();
            if (auto t = info->getTimeInSamples())
            {
                hasPos = true;
                pos = (int64_t) *t;
            }
        }
    }
    hostPlaying = playing;
    const int nCh = juce::jmin(buffer.getNumChannels(), 2);
    const int n = buffer.getNumSamples();
    if (nCh < 1) return;

    if (playing)
    {
        previewPlaying.store(false);
        manualCursor.store(false);
        previewSample.store(pos);
        lastHostPos = pos;

        // Cache incoming dry main-track audio by project sample position for live retuned preview when host stops
        if (hasPos && captureMaxCap > 0)
        {
            const int64_t endPos = pos + n;
            if (endPos > 0 && pos < captureMaxCap)
            {
                const int64_t c0 = juce::jmax<int64_t>(0, pos);
                const int64_t c1 = juce::jmin<int64_t>(captureMaxCap, endPos);
                const int startOff = (int) (c0 - pos);
                const int count = (int) (c1 - c0);
                for (int c = 0; c < 2; ++c)
                {
                    const int srcCh = juce::jmin(c, nCh - 1);
                    std::memcpy(captureBuf[c].data() + (size_t) c0,
                                buffer.getReadPointer(srcCh) + startOff,
                                (size_t) count * sizeof(float));
                }
                if (!captureValid.load())
                {
                    captureMinSample.store(c0);
                    captureMaxSample.store(c1);
                    captureValid.store(true);
                }
                else
                {
                    if (c0 < captureMinSample.load()) captureMinSample.store(c0);
                    if (c1 > captureMaxSample.load()) captureMaxSample.store(c1);
                }
            }
        }

        engine.process(buffer.getArrayOfWritePointers(), nCh, n, true, hasPos, pos);
        return;
    }

    if (hasPos && pos != lastHostPos)
    {
        if (!previewPlaying.load())
        {
            previewSample.store(pos);
            manualCursor.store(false);
        }
        lastHostPos = pos;
    }

    if (previewPlaying.load() && captureValid.load() && captureMaxCap > 0)
    {
        const int64_t cur = previewSample.load();
        const int64_t cMin = captureMinSample.load();
        const int64_t cMax = captureMaxSample.load();

        buffer.clear();
        const int64_t s0 = juce::jmax(cMin, cur);
        const int64_t s1 = juce::jmin(cMax, cur + n);
        if (s1 > s0)
        {
            const int dstOff = (int) (s0 - cur);
            const int count = (int) (s1 - s0);
            for (int c = 0; c < buffer.getNumChannels(); ++c)
            {
                const int srcCh = juce::jmin(c, 1);
                std::memcpy(buffer.getWritePointer(c) + dstOff,
                            captureBuf[srcCh].data() + (size_t) s0,
                            (size_t) count * sizeof(float));
            }
        }

        // Feed captured dry main track through the live Vocal Contour retuning engine
        engine.process(buffer.getArrayOfWritePointers(), nCh, n, true, true, cur);

        const int64_t nextCur = cur + n;
        previewSample.store(nextCur);
        if (nextCur >= cMax + (int64_t) engine.latencySamples())
            previewPlaying.store(false);
    }
    else
    {
        engine.process(buffer.getArrayOfWritePointers(), nCh, n, false, hasPos, pos);
    }
}

juce::AudioProcessorEditor* VocalContourProcessor::createEditor()
{
    return new VocalContourEditor(*this);
}

void VocalContourProcessor::loadReference(const juce::File& f)
{
    if (loader.joinable()) loader.join();
    refPath = f.getFullPathName();
    refName = f.getFileName();
    refError = ErrNone;
    refState = RefReading;
    loader = std::thread([this, f]() {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r(fm.createReaderFor(f));
        if (r == nullptr) { refError = ErrUnreadable; refState = RefFailed; return; }
        const double sr = r->sampleRate;
        const juce::int64 n = r->lengthInSamples;
        if (sr <= 0.0 || (double) n < sr * 0.5) { refError = ErrTooShort; refState = RefFailed; return; }
        std::vector<float> mono;
        mono.reserve((size_t) n);
        const int chunk = 65536;
        juce::AudioBuffer<float> buf((int) r->numChannels, chunk);
        for (juce::int64 pos = 0; pos < n; pos += chunk)
        {
            const int len = (int) juce::jmin<juce::int64>(chunk, n - pos);
            buf.clear();
            r->read(&buf, 0, len, pos, true, true);
            for (int i = 0; i < len; ++i)
            {
                float s = 0.0f;
                for (int c = 0; c < buf.getNumChannels(); ++c) s += buf.getSample(c, i);
                mono.push_back(s / (float) buf.getNumChannels());
            }
        }
        refState = RefAnalysing;
        engine.loadReferenceAsync(std::move(mono), sr, [this](bool ok) {
            if (!ok) refError = ErrNoPitch;
            refState = ok ? RefReady : RefFailed;
        });
    });
}

bool VocalContourProcessor::togglePreviewPlay()
{
    if (hostPlaying.load()) return false;
    if (previewPlaying.load())
    {
        previewPlaying.store(false);
        return true;
    }
    if (!captureValid.load())
        return false;

    const int64_t cMin = captureMinSample.load();
    const int64_t cMax = captureMaxSample.load();
    if (previewSample.load() >= cMax)
        previewSample.store(cMin);

    manualCursor.store(true);
    previewPlaying.store(true);
    return true;
}

void VocalContourProcessor::stopPreview()
{
    previewPlaying.store(false);
}

void VocalContourProcessor::rewindTimeline()
{
    previewSample.store(0);
    manualCursor.store(true);
}

void VocalContourProcessor::seekTimelineSeconds(double sec)
{
    const double sr = juce::jmax(1.0, engine.sampleRate());
    previewSample.store((int64_t) std::llround(juce::jmax(0.0, sec) * sr));
    manualCursor.store(true);
}

double VocalContourProcessor::currentTimelineSeconds() const
{
    const double sr = juce::jmax(1.0, engine.sampleRate());
    if (hostPlaying.load())
        return (double) engine.lastProjectSample() / sr;
    if (previewPlaying.load() || manualCursor.load())
        return (double) previewSample.load() / sr;
    return (double) engine.lastProjectSample() / sr;
}

void VocalContourProcessor::setRegions(std::vector<Region> r)
{
    for (auto& x : r)
    {
        if (x.endSec < x.startSec) std::swap(x.startSec, x.endSec);
        x.pct = juce::jlimit(0.0f, 1.0f, x.pct);
    }
    {
        const juce::ScopedLock sl(regionLock);
        regions = r;
    }
    engine.setRegions(r);
}

void VocalContourProcessor::getStateInformation(juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty("refPath", refPath, nullptr);
    state.setProperty("dark", darkUi, nullptr);
    {
        juce::String s;
        for (auto& r : getRegions()) s << juce::String(r.startSec, 3) << "," << juce::String(r.endSec, 3) << "," << juce::String(r.pct, 3) << ";";
        state.setProperty("regions", s, nullptr);
    }
    if (auto xml = state.createXml()) copyXmlToBinary(*xml, dest);
}

void VocalContourProcessor::setStateInformation(const void* data, int size)
{
    if (auto xml = getXmlFromBinary(data, size))
    {
        if (xml->hasTagName(apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml(*xml);
            apvts.replaceState(tree);
            darkUi = (bool) tree.getProperty("dark", true);
            {
                std::vector<Region> r;
                for (auto& item : juce::StringArray::fromTokens(tree.getProperty("regions", "").toString(), ";", ""))
                {
                    auto f = juce::StringArray::fromTokens(item, ",", "");
                    if (f.size() == 3) r.push_back({ f[0].getDoubleValue(), f[1].getDoubleValue(), f[2].getFloatValue() });
                }
                setRegions(r);
            }
            const juce::String path = tree.getProperty("refPath", "").toString();
            if (path.isNotEmpty())
            {
                juce::File f(path);
                if (f.existsAsFile())
                    juce::MessageManager::callAsync([this, f]() { loadReference(f); });
            }
        }
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new VocalContourProcessor();
}
