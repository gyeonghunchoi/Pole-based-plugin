#pragma once

#include "../ai/AiClient.h"
#include "Controls.h"

namespace cef
{

juce::PropertiesFile& userSettings();   // language, AI model names. Never the API key.

// Where the API key and the model name are entered.
class AiSettingsPanel final : public juce::Component
{
public:
    explicit AiSettingsPanel (const Language&);
    void refresh();
    void paint (juce::Graphics&) override;
    void resized() override;
    std::function<void()> onClose;

    static juce::String modelSettingName (Provider p)    { return "aiModel" + providerName (p); }

private:
    void save();

    const Language& language;
    juce::TextEditor keyEditor, modelEditor;
    juce::TextButton saveButton, deleteButton, closeButton;
    juce::String status;
};

// Prompt line, the AI's proposal with Apply / Discard, and Undo.
class AiPanel final : public juce::Component
{
public:
    AiPanel (juce::AudioProcessorValueTreeState&, const Language&);
    void refreshTexts();
    void paint (juce::Graphics&) override;
    void resized() override;

    std::function<void()> onOpenSettings;

private:
    void send();
    void show (const AiResult&);
    void apply();
    void undo();
    void updateButtons();

    juce::AudioProcessorValueTreeState& state;
    const Language& language;
    juce::TextEditor prompt;
    juce::TextButton sendButton, settingsButton, applyButton, discardButton, undoButton;

    juce::String message, detail;
    bool waiting = false;
    std::optional<Proposal> proposal;
    std::optional<FilterSettings> beforeApply;
    AiClient client;
};

} // namespace cef
