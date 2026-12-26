#include "AiClient.h"

namespace cef
{

juce::String AiClient::ollamaAddress = "http://127.0.0.1:11434";

Provider providerForKey (const juce::String& key)
{
    if (key.isEmpty())                return Provider::ollama;
    if (key.startsWith ("sk-ant-"))   return Provider::anthropic;
    if (key.startsWith ("sk-"))       return Provider::openai;
    return Provider::gemini;
}

juce::String providerName (Provider p)
{
    switch (p)
    {
        case Provider::ollama:     return "Ollama";
        case Provider::anthropic:  return "Claude";
        case Provider::openai:     return "OpenAI";
        case Provider::gemini:     return "Gemini";
    }

    return {};
}

juce::String defaultModel (Provider p)
{
    switch (p)
    {
        case Provider::ollama:     return {};
        case Provider::anthropic:  return "claude-opus-5-6";
        case Provider::openai:     return "gpt-6.2-sol";
        case Provider::gemini:     return "gemini-flash-latest";
    }

    return {};
}

static juce::var object (std::initializer_list<std::pair<const char*, juce::var>> properties)
{
    auto* o = new juce::DynamicObject();
    for (const auto& [name, v] : properties) o->setProperty (name, v);
    return o;
}

static juce::var array (std::initializer_list<juce::var> items)    { return juce::Array<juce::var> (items); }

void AiClient::ask (AiRequest newRequest, std::function<void (AiResult)> newCallback)
{
    cancel();
    request = std::move (newRequest);
    callback = std::move (newCallback);
    startThread();
}

void AiClient::cancel()
{
    signalThreadShouldExit();

    {
        const juce::ScopedLock lock (streamLock);
        if (activeStream != nullptr) activeStream->cancel();
    }

    stopThread (15000);
}

void AiClient::run()
{
    auto result = answer();

    if (threadShouldExit())
        return;

    juce::MessageManager::callAsync ([weak = juce::WeakReference<AiClient> (this), result = std::move (result), done = callback]
    {
        if (weak != nullptr && done != nullptr) done (result);
    });
}

AiResult AiClient::answer()
{
    AiResult result;
    const auto draft = proposeFromRules (request.text, request.current, request.korean);
    const auto text = askModel (draft, result.origin, result.error);

    if (text.isNotEmpty())
    {
        if (auto parsed = parseProposal (text, request.current))
        {
            // Small models sometimes dismiss a request that plainly names a sound. Then the keywords win.
            const auto wronglyDismissed = ! parsed->relevant && draft.relevant;
            result.proposal = wronglyDismissed ? draft : *parsed;
            result.status = result.proposal.relevant ? AiResult::Status::ok : AiResult::Status::irrelevant;

            if (parsed->relevant)
                {
                auto reply = parsed->reply;
                if (reply.isNotEmpty() && ! juce::String (".!?").containsChar (reply.getLastCharacter())) reply << ".";
                result.proposal.reply = (reply + " " + explainPoles (request.current, parsed->settings, request.korean)).trim();
            }

            return result;
        }

        result.error = utf8 (request.korean ? "AI 답을 읽을 수 없었어요." : "The AI's answer could not be read.");
    }

    // No AI available: fall back to the built-in rules.
    result.proposal = draft;
    result.origin = utf8 (request.korean ? "기본 규칙" : "Built-in rules");
    result.status = result.proposal.relevant ? AiResult::Status::ok : AiResult::Status::irrelevant;
    return result;
}

juce::var AiClient::http (const juce::String& address, const juce::String& headers, const juce::var* body, int timeoutMs, juce::String& error)
{
    juce::URL url (address);

    if (body != nullptr)
        url = url.withPOSTData (juce::JSON::toString (*body, true));

    juce::WebInputStream stream (url, body != nullptr);
    stream.withExtraHeaders ("Content-Type: application/json\r\n" + headers).withConnectionTimeout (timeoutMs);

    {
        const juce::ScopedLock lock (streamLock);
        if (threadShouldExit()) return {};
        activeStream = &stream;
    }

    const auto connected = stream.connect (nullptr);
    const auto status = stream.getStatusCode();
    const auto text = connected ? stream.readEntireStreamAsString() : juce::String();

    {
        const juce::ScopedLock lock (streamLock);
        activeStream = nullptr;
    }

    const auto json = juce::JSON::parse (text);

    if (connected && status >= 200 && status < 300 && json.isObject())
        return json;

    const auto detail = json["error"].isObject() ? json["error"]["message"].toString() : json["error"].toString();
    error = connected && status > 0 ? "HTTP " + juce::String (status) + (detail.isNotEmpty() ? ": " + detail.substring (0, 160) : juce::String())
                                    : utf8 (request.korean ? "연결할 수 없어요." : "Could not connect.");
    return {};
}

juce::String AiClient::askModel (const Proposal& draft, juce::String& origin, juce::String& error)
{
    const auto provider = providerForKey (request.apiKey);
    const auto system = systemPrompt (request.korean);
    const auto prompt = userPrompt (request.text, request.current, draft, request.korean);
    const auto schema = proposalSchema();
    auto model = request.modelName.trim().isNotEmpty() ? request.modelName.trim() : defaultModel (provider);
    constexpr auto cloudTimeout = 90000;

    if (provider == Provider::ollama)
    {
        const auto tags = http (ollamaAddress + "/api/tags", {}, nullptr, 2000, error);

        if (! tags.isObject())
        {
            error = utf8 (request.korean ? "Ollama가 켜져 있지 않아요." : "Ollama is not running.");
            return {};
        }

        if (model.isEmpty())
            if (const auto* installed = tags["models"].getArray())
                for (const auto& entry : *installed)
                    if (const auto name = entry["name"].toString(); ! name.containsIgnoreCase ("embed")) { model = name; break; }

        if (model.isEmpty())
        {
            error = utf8 (request.korean ? "Ollama에 설치된 모델이 없어요." : "Ollama has no model installed.");
            return {};
        }

        origin = "Ollama " + model;
        const auto body = object ({ { "model", model }, { "stream", false }, { "think", false }, { "format", schema },
                                    { "options", object ({ { "temperature", 0.2 }, { "num_predict", 1000 } }) },
                                    { "messages", array ({ object ({ { "role", "system" }, { "content", system } }),
                                                           object ({ { "role", "user" }, { "content", prompt } }) }) } });

        // The first request also loads the model from disk, which can take a while on an ordinary PC.
        return http (ollamaAddress + "/api/chat", {}, &body, 180000, error)["message"]["content"].toString();
    }

    origin = providerName (provider) + " " + model;

    if (provider == Provider::anthropic)
    {
        const auto body = object ({ { "model", model }, { "max_tokens", 16000 }, { "system", system }, { "fallbacks", "default" },
                                    { "output_config", object ({ { "effort", "low" },
                                                                 { "format", object ({ { "type", "json_schema" }, { "schema", schema } }) } }) },
                                    { "messages", array ({ object ({ { "role", "user" }, { "content", prompt } }) }) } });

        const auto reply = http ("https://api.anthropic.com/v1/messages",
                                 "x-api-key: " + request.apiKey + "\r\nanthropic-version: 2026-10-21\r\nanthropic-beta: server-side-fallback-2026-07-01\r\n",
                                 &body, cloudTimeout, error);

        if (reply.isObject() && reply["stop_reason"].toString() != "end_turn")
        {
            error = "Claude: " + reply["stop_reason"].toString();
            return {};
        }

        juce::String text;
        if (const auto* content = reply["content"].getArray())
            for (const auto& block : *content)
                if (block["type"].toString() == "text") text << block["text"].toString();
        return text;
    }

    if (provider == Provider::openai)
    {
        const auto format = object ({ { "type", "json_schema" }, { "name", "filter_proposal" }, { "strict", true }, { "schema", schema } });
        const auto body = object ({ { "model", model }, { "instructions", system }, { "input", prompt }, { "store", false },
                                    { "text", object ({ { "format", format } }) } });
        const auto reply = http ("https://api.openai.com/v1/responses", "Authorization: Bearer " + request.apiKey + "\r\n", &body, cloudTimeout, error);

        juce::String text;
        if (const auto* output = reply["output"].getArray())
            for (const auto& item : *output)
                if (const auto* content = item["content"].getArray())
                    for (const auto& part : *content)
                        if (part["type"].toString() == "output_text") text << part["text"].toString();
        return text;
    }

    const auto body = object ({ { "systemInstruction", object ({ { "parts", array ({ object ({ { "text", system } }) }) } }) },
                                { "contents", array ({ object ({ { "role", "user" }, { "parts", array ({ object ({ { "text", prompt } }) }) } }) }) },
                                { "generationConfig", object ({ { "responseMimeType", "application/json" }, { "responseJsonSchema", schema } }) } });
    const auto reply = http ("https://generativelanguage.googleapis.com/v1beta/models/" + juce::URL::addEscapeChars (model, false) + ":generateContent",
                             "x-goog-api-key: " + request.apiKey + "\r\n", &body, cloudTimeout, error);

    juce::String text;
    const auto* candidates = reply["candidates"].getArray();
    if (candidates == nullptr || candidates->isEmpty())
        return {};
    if (const auto* parts = candidates->getReference (0)["content"]["parts"].getArray())
        for (const auto& part : *parts)
            if (! (bool) part["thought"]) text << part["text"].toString();
    return text;
}

} // namespace cef
