#pragma once

#include <juce_core/juce_core.h>

// The API key lives in the operating system's credential store (Windows Credential Manager), never in a
// project, preset or settings file. Where no store is supported it is kept in memory until the app closes.
namespace cef::KeyVault
{
    juce::String load();
    bool save (const juce::String& key);   // false if it could only be kept in memory
    void remove();
}
