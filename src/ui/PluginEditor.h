#pragma once

#include "../PluginProcessor.h"
#include "AiPanel.h"
#include "FilterGuide.h"
#include "LevelScope.h"
#include "ModelPicker.h"
#include "OscillatorPanel.h"
#include "Plots.h"
#include "PolePlane.h"

namespace cef
{

// Everything is laid out at a fixed size and scaled as one piece to whatever the window is.
class MainView final : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit MainView (CEFilterProcessor&);
    ~MainView() override;

    static constexpr int width = 1000, pluginHeight = 814;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void parentHierarchyChanged() override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;

    // Opens the guide of a filter in the Lab, as the "?" buttons do.
    void showGuide (Model);
    void showOthers (bool);
    FilterGuide& getGuide()    { return guide; }

private:
    void timerCallback() override;
    void refreshTexts();
    void setLab (bool);
    void selectModel (Model);
    void closeGuide();
    void refreshModelSwitch();
    void attachRate();
    void updateDesign();
    void paintEquation (juce::Graphics&, juce::Rectangle<int>) const;
    void gesture (bool begin, const char* wnID, const char* zetaID);
    void place (const char* wnID, const char* zetaID, double wnHz, double zeta);
    void drag (double wnHz, double zeta)    { place (id::wn, id::zeta, wnHz, zeta); }
    void storeB();
    void swapAB();

    CEFilterProcessor& processor;
    juce::AudioProcessorValueTreeState& state;
    Language language;
    bool lab = false;

    Segments modeSwitch, languageSwitch, modelSwitch, shapeSwitch;
    FrequencyPlot response { language, FrequencyPlot::Kind::magnitude }, phase { language, FrequencyPlot::Kind::phase };
    StepPlot step { language };
    PolePlane plane { language };
    LevelScope scope;
    OtherModels others { language };
    FilterGuide guide { language };
    Knob wnKnob, zetaKnob, feedbackKnob, driveKnob, rateKnob, depthKnob, mixKnob, outputKnob, morphKnob, splitKnob, trackingKnob;
    juce::TextButton syncButton, storeButton, swapButton, helpButton;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> syncAttachment;
    AiPanel ai { state, language };
    AiSettingsPanel aiSettings { language };
    std::unique_ptr<OscillatorPanel> oscillator;

    FilterDesign design;
    double heldWcHz = 1000.0;    // stage cutoff kept still while the loop gain knob is turned
    int attachedRateMode = -1, shownModel = -1, tick = 0;
    juce::Rectangle<int> equationArea, morphArea, residualArea;
};

} // namespace cef

class CEFilterEditor final : public juce::AudioProcessorEditor
{
public:
    explicit CEFilterEditor (CEFilterProcessor&);
    ~CEFilterEditor() override;
    cef::MainView& getView()                   { return view; }

    void paint (juce::Graphics& g) override    { g.fillAll (cef::colour::background); }
    void resized() override;
    void parentHierarchyChanged() override;

private:
    cef::Theme theme;
    cef::MainView view;
    juce::TooltipWindow tooltips { this, 500 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CEFilterEditor)
};
