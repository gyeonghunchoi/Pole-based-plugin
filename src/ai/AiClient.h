#pragma once

#include "Proposal.h"

#include <juce_events/juce_events.h>

namespace cef
{

enum class Provider { ollama, anthropic, openai, gemini };

Provider providerForKey (const juce::String& apiKey);   // no key means Ollama
juce::String providerName (Provider);
juce::String defaultModel (Provider);                   // empty for Ollama: use whatever is installed

struct AiRequest
{
    juce::String text;
    FilterSettings current;
    bool korean = true;
    juce::String apiKey;       // empty: local Ollama
    juce::String modelName;    // empty: default
};

struct AiResult
{
    enum class Status { ok, irrelevant, failed };
    Status status = Status::failed;
    Proposal proposal;
    juce::String origin;    // which AI answered
    juce::String error;     // what went wrong with the AI, also set when the rules stepped in
};

// Talks to the AI on its own thread. The audio thread is never involved.
class AiClient final : private juce::Thread
{
public:
    AiClient() : Thread ("CEFilter AI") {}
    ~AiClient() override    { cancel(); }

    // The callback arrives on the message thread, unless cancelled or this object is gone.
    void ask (AiRequest, std::function<void (AiResult)>);
    void cancel();

    static juce::String ollamaAddress;

private:
    void run() override;
    AiResult answer();
    juce::String askModel (const Proposal& draft, juce::String& origin, juce::String& error);
    juce::var http (const juce::String& url, const juce::String& headers, const juce::var* body, int timeoutMs, juce::String& error);

    AiRequest request;
    std::function<void (AiResult)> callback;
    juce::CriticalSection streamLock;
    juce::WebInputStream* activeStream = nullptr;

    JUCE_DECLARE_WEAK_REFERENCEABLE (AiClient)
};

} // namespace cef
