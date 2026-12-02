#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

// The whole window is laid out on a fixed design canvas and scaled to the host window,
// so it stays crisp and keeps its proportions at any size.
class VocalContourEditor : public juce::AudioProcessorEditor,
                           public juce::FileDragAndDropTarget
{
public:
    explicit VocalContourEditor(VocalContourProcessor&);
    ~VocalContourEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;
    void fileDragEnter(const juce::StringArray&, int, int) override;
    void fileDragExit(const juce::StringArray&) override;

    struct Impl;

private:
    std::unique_ptr<Impl> impl;
    juce::ComponentBoundsConstrainer constrainer;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VocalContourEditor)
};
