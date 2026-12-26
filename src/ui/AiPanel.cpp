#include "AiPanel.h"

#include "../ai/KeyVault.h"

namespace cef
{

juce::PropertiesFile& userSettings()
{
    static juce::PropertiesFile file ([]
    {
        juce::PropertiesFile::Options o;
        o.applicationName = "CEFilterSettings";
        o.filenameSuffix = ".xml";
        o.folderName = "CEFilter";
        o.osxLibrarySubFolder = "Application Support";
        o.millisecondsBeforeSaving = 0;
        return o;
    }());

    return file;
}

//==============================================================================
AiSettingsPanel::AiSettingsPanel (const Language& l) : language (l)
{
    keyEditor.setPasswordCharacter (juce::juce_wchar (0x2022));

    for (auto* editor : { &keyEditor, &modelEditor })
    {
        editor->setFont (font (13.0f));
        editor->setIndents (8, 7);
        editor->onReturnKey = [this] { save(); };
        addAndMakeVisible (editor);
    }

    saveButton.getProperties().set ("primary", true);
    saveButton.onClick = [this] { save(); };
    closeButton.onClick = [this] { onClose(); };
    deleteButton.onClick = [this]
    {
        KeyVault::remove();
        refresh();
        status = language ("키를 지웠어요. 이제 Ollama를 써요.", "Key deleted. Using Ollama now.");
        repaint();
    };

    for (auto* button : { &saveButton, &deleteButton, &closeButton })
        addAndMakeVisible (button);

    refresh();
}

void AiSettingsPanel::refresh()
{
    const auto key = KeyVault::load();
    const auto provider = providerForKey (key);

    saveButton.setButtonText (language ("저장", "Save"));
    deleteButton.setButtonText (language ("키 삭제", "Delete key"));
    closeButton.setButtonText (language ("닫기", "Close"));
    deleteButton.setEnabled (key.isNotEmpty());

    keyEditor.clear();
    keyEditor.setTextToShowWhenEmpty (key.isEmpty() ? language ("비워 두면 무료 Ollama를 써요", "Leave empty to use free Ollama")
                                                    : language ("저장된 키 사용 중 (바꾸려면 새 키 입력)", "Using the stored key (type to replace)"), colour::faint);
    modelEditor.setText (userSettings().getValue (modelSettingName (provider)), false);
    const auto model = defaultModel (provider);
    modelEditor.setTextToShowWhenEmpty (model.isEmpty() ? language ("비워 두면 설치된 첫 번째 모델", "Leave empty for the first installed model") : model, colour::faint);
    status = language ("지금 쓰는 AI: ", "Current AI: ") + providerName (provider);
    repaint();
}

void AiSettingsPanel::save()
{
    const auto key = keyEditor.getText().removeCharacters (" \t\r\n");
    const auto before = providerForKey (KeyVault::load());
    const auto stored = key.isEmpty() || KeyVault::save (key);
    const auto after = providerForKey (KeyVault::load());

    // A model name belongs to one provider. If the key switches providers, the old name does not apply.
    if (before == after)
        userSettings().setValue (modelSettingName (after), modelEditor.getText().trim());

    userSettings().saveIfNeeded();
    refresh();

    status = stored ? language ("저장했어요. 지금 쓰는 AI: ", "Saved. Current AI: ") + providerName (after)
                    : language ("이 컴퓨터에서는 앱을 닫을 때까지만 키를 기억해요.", "On this system the key is only kept until you close the app.");
    repaint();
}

void AiSettingsPanel::paint (juce::Graphics& g)
{
    drawCard (g, getLocalBounds().toFloat());
    auto area = getLocalBounds().reduced (20, 16);
    g.setColour (colour::ink);
    g.setFont (font (16.0f, true));
    g.drawText (language ("AI 설정", "AI settings"), area.removeFromTop (24), juce::Justification::left);
    g.setColour (colour::muted);
    g.setFont (font (12.5f));
    g.drawFittedText (language ("기본은 내 PC에서 도는 Ollama예요. ollama.com에서 설치하고 모델을 하나 받아 두면 돼요. "
                                "API 키를 넣으면 Claude, OpenAI, Gemini 중 키에 맞는 AI를 써요. 이때 프롬프트와 현재 노브 값이 그 회사로 전송돼요.",
                                "By default CEFilter uses Ollama on your own PC. Install it from ollama.com and download a model. "
                                "With an API key it uses Claude, OpenAI or Gemini, whichever the key belongs to. Your prompt and current knob values are then sent to that company."),
                      area.removeFromTop (56), juce::Justification::topLeft, 3, 0.9f);

    g.setFont (font (12.5f, true));
    g.setColour (colour::ink);
    g.drawText (language ("API 키", "API key"), keyEditor.getBounds().translated (0, -20).withHeight (18), juce::Justification::left);
    g.drawText (language ("모델 이름", "Model name"), modelEditor.getBounds().translated (0, -20).withHeight (18), juce::Justification::left);
    g.setColour (colour::accent);
    g.drawFittedText (status, getLocalBounds().reduced (20, 16).removeFromBottom (30).withTrimmedRight (270), juce::Justification::centredLeft, 2, 0.85f);
}

void AiSettingsPanel::resized()
{
    auto area = getLocalBounds().reduced (20, 16);
    auto buttons = area.removeFromBottom (30);
    closeButton.setBounds (buttons.removeFromRight (74));
    buttons.removeFromRight (8);
    deleteButton.setBounds (buttons.removeFromRight (84));
    buttons.removeFromRight (8);
    saveButton.setBounds (buttons.removeFromRight (74));
    area.removeFromTop (24 + 56 + 24);
    keyEditor.setBounds (area.removeFromTop (32));
    area.removeFromTop (28);
    modelEditor.setBounds (area.removeFromTop (32));
}

//==============================================================================
AiPanel::AiPanel (juce::AudioProcessorValueTreeState& s, const Language& l) : state (s), language (l)
{
    prompt.setFont (font (14.0f));
    prompt.setIndents (10, 8);
    prompt.setInputRestrictions (500);
    prompt.onReturnKey = [this] { send(); };
    sendButton.onClick = [this]
    {
        if (waiting) { client.cancel(); waiting = false; message = {}; updateButtons(); }
        else send();
    };
    settingsButton.onClick = [this] { onOpenSettings(); };
    applyButton.onClick = [this] { apply(); };
    discardButton.onClick = [this] { proposal.reset(); message = detail = {}; updateButtons(); };
    undoButton.onClick = [this] { undo(); };
    applyButton.getProperties().set ("primary", true);

    addAndMakeVisible (prompt);
    for (auto* b : { &sendButton, &settingsButton, &applyButton, &discardButton, &undoButton })
        addChildComponent (b);

    refreshTexts();
}

void AiPanel::refreshTexts()
{
    prompt.setTextToShowWhenEmpty (language ("원하는 소리를 적어 보세요. 예: 애시드 하우스처럼 위용위용하게", "Describe the sound you want, e.g. a squelchy acid house filter"), colour::faint);
    settingsButton.setButtonText (language ("AI 설정", "AI setup"));
    applyButton.setButtonText (language ("적용", "Apply"));
    discardButton.setButtonText (language ("취소", "Discard"));
    undoButton.setButtonText (language ("되돌리기", "Undo"));
    updateButtons();
}

void AiPanel::updateButtons()
{
    sendButton.setButtonText (waiting ? language ("중지", "Stop") : language ("물어보기", "Ask"));
    sendButton.setVisible (true);
    settingsButton.setVisible (true);
    applyButton.setVisible (proposal.has_value());
    discardButton.setVisible (proposal.has_value());
    undoButton.setVisible (! proposal.has_value() && beforeApply.has_value() && ! waiting);
    repaint();
}

void AiPanel::send()
{
    const auto text = prompt.getText().trim();
    if (text.isEmpty() || waiting) return;

    AiRequest request;
    request.text = text;
    request.current = FilterSettings::read (state);
    request.korean = language.korean;
    request.apiKey = KeyVault::load();
    request.modelName = userSettings().getValue (AiSettingsPanel::modelSettingName (providerForKey (request.apiKey)));

    waiting = true;
    proposal.reset();
    message = language ("생각하는 중이에요… Ollama는 그래픽카드가 없으면 1분쯤 걸릴 수 있어요.", "Thinking… Ollama can take about a minute without a graphics card.");
    detail = {};
    updateButtons();
    client.ask (std::move (request), [this] (const AiResult& result) { show (result); });
}

void AiPanel::show (const AiResult& result)
{
    waiting = false;
    const auto origin = result.error.isNotEmpty() ? result.error + language (" 기본 규칙으로 답했어요.", " Answered with the built-in rules.") : result.origin;

    if (result.status != AiResult::Status::ok)
    {
        message = language ("필터와 관련 없는 요청이라 무시했어요.", "Ignored: this is not about the filter.");
        detail = result.error.isNotEmpty() ? result.error + language (" 기본 규칙은 '무그', '배음', '4마디'처럼 소리에 관한 단어만 알아들어요.",
                                                                      " The built-in rules only know sound words such as 'moog', 'warm' or '4 bar'.")
                                           : juce::String();
    }
    else
    {
        const auto changes = describeChanges (FilterSettings::read (state), result.proposal.settings);

        if (changes.isEmpty())
        {
            message = result.proposal.reply.isNotEmpty() ? result.proposal.reply : language ("바꿀 것이 없어요.", "Nothing to change.");
            detail = origin;
        }
        else
        {
            proposal = result.proposal;
            message = changes.joinIntoString (utf8 ("   ·   "));
            detail = result.proposal.reply + "  (" + origin + ")";
        }
    }

    updateButtons();
}

void AiPanel::apply()
{
    if (! proposal) return;
    beforeApply = FilterSettings::read (state);
    proposal->settings.write (state);
    proposal.reset();
    message = language ("적용했어요. 마음에 안 들면 되돌리기를 누르세요.", "Applied. Press Undo if you do not like it.");
    updateButtons();
}

void AiPanel::undo()
{
    if (! beforeApply) return;
    beforeApply->write (state);
    beforeApply.reset();
    message = language ("적용하기 전으로 되돌렸어요.", "Back to where you were before.");
    detail = {};
    updateButtons();
}

void AiPanel::paint (juce::Graphics& g)
{
    drawCard (g, getLocalBounds().toFloat());
    auto area = getLocalBounds().reduced (14, 10).withTrimmedTop (40);

    if (proposal || beforeApply) area.removeFromRight (170);

    g.setColour (message.isEmpty() ? colour::muted : colour::ink);
    g.setFont (font (12.5f, message.isNotEmpty()));
    g.drawFittedText (message.isEmpty() ? language ("AI는 값을 제안만 해요. 적용을 눌러야 바뀌고, 언제든 되돌릴 수 있어요.", "The AI only suggests values. Nothing changes until you press Apply, and you can undo it.")
                                        : message, area.removeFromTop (18), juce::Justification::centredLeft, 1, 0.7f);
    g.setColour (colour::muted);
    g.setFont (font (11.5f));
    g.drawFittedText (detail, area, juce::Justification::topLeft, 2, 0.85f);
}

void AiPanel::resized()
{
    auto area = getLocalBounds().reduced (14, 10);
    auto top = area.removeFromTop (34);
    settingsButton.setBounds (top.removeFromRight (80));
    top.removeFromRight (8);
    sendButton.setBounds (top.removeFromRight (84));
    top.removeFromRight (8);
    prompt.setBounds (top);

    auto buttons = area.withTrimmedTop (8).removeFromTop (28).removeFromRight (160);
    undoButton.setBounds (buttons.withTrimmedLeft (76));
    discardButton.setBounds (buttons.removeFromRight (76));
    buttons.removeFromRight (8);
    applyButton.setBounds (buttons);
}

} // namespace cef
