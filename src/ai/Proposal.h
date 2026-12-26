#pragma once

#include "../Parameters.h"

// What the AI may do: propose filter settings plus a sentence of explanation. Nothing else. Every value
// passes through FilterSettings::limit(), so no reply can push the filter outside its stable range.
namespace cef
{

struct Proposal
{
    bool relevant = false;
    FilterSettings settings;
    juce::String reply;
};

juce::String systemPrompt (bool korean);
juce::String userPrompt (const juce::String& request, const FilterSettings& current, const Proposal& draft, bool korean);
juce::var proposalSchema();

// Empty if the text holds no usable JSON object.
std::optional<Proposal> parseProposal (const juce::String& text, const FilterSettings& current);

// Keyword rules that work without any AI installed. Unrelated text comes back with relevant = false.
Proposal proposeFromRules (const juce::String& request, const FilterSettings& current, bool korean);

// What happens to the poles, worked out from the numbers. Language models get this wrong too often.
juce::String explainPoles (const FilterSettings& before, const FilterSettings& after, bool korean);

// "Model LP -> Moog", "zeta 0.70 -> 0.12" ...
juce::StringArray describeChanges (const FilterSettings& before, const FilterSettings& after);

} // namespace cef
