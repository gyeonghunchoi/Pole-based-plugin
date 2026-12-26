// Checks the plugin as a host sees it, and the parts of the AI that need no AI.
// With --screenshots <folder> it also renders both views to PNG files.
#include "PluginProcessor.h"
#include "ai/AiClient.h"
#include "ui/PluginEditor.h"

#include <iostream>

using namespace cef;

static int failures = 0;

static void check (bool ok, const juce::String& what, const juce::String& detail = {})
{
    if (! ok) ++failures;
    std::cout << (ok ? "ok    " : "FAIL  ") << what << (detail.isNotEmpty() ? "  (" + detail + ")" : juce::String()) << std::endl;
}

struct FixedPlayHead final : juce::AudioPlayHead
{
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setBpm (120.0);
        info.setPpqPosition (ppq);
        info.setIsPlaying (true);
        info.setTimeSignature (TimeSignature { 4, 4 });
        return info;
    }

    double ppq = 0.0;
};

static void processing()
{
    for (auto rate : { 44100.0, 48000.0, 192000.0 })
        for (auto blockSize : { 1, 64, 512 })
        {
            CEFilterProcessor p;
            p.setRateAndBufferSizeDetails (rate, blockSize);
            p.prepareToPlay (rate, blockSize);
            setParameter (p.state, id::model, 3);
            setParameter (p.state, id::zeta, 0.1);
            juce::MidiBuffer midi;
            auto finite = true;

            // The last block is bigger than announced, which some hosts do.
            for (int i = 0; i < 50; ++i)
            {
                juce::AudioBuffer<float> b (2, i == 49 ? blockSize * 3 : blockSize);
                for (int n = 0; n < b.getNumSamples(); ++n)
                    for (int ch = 0; ch < 2; ++ch) b.setSample (ch, n, n % 50 < 25 ? 0.5f : -0.5f);
                p.processBlock (b, midi);
                finite = finite && std::isfinite (b.getMagnitude (0, b.getNumSamples())) && b.getMagnitude (0, b.getNumSamples()) <= 2.2f;
            }

            if (! finite) check (false, "output is finite", juce::String (rate) + " / " + juce::String (blockSize));
        }

    CEFilterProcessor p;
    p.setRateAndBufferSizeDetails (48000.0, 512);
    p.prepareToPlay (48000.0, 512);
    check (p.getLatencySamples() <= 8, "latency is close to zero", juce::String (p.getLatencySamples()) + " samples");
    check (! p.acceptsMidi() && p.state.getParameter (id::oscWave) == nullptr, "as a plugin there is no oscillator");

    // Where does an impulse come out? The host compensates by the reported latency.
    setParameter (p.state, id::mix, 0.0);
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> warmUp (2, 512), b (2, 512);
    warmUp.clear();
    for (int i = 0; i < 20; ++i) p.processBlock (warmUp, midi);
    b.clear();
    b.setSample (0, 100, 1.0f);
    p.processBlock (b, midi);
    auto peakAt = 0;
    for (int n = 0; n < 512; ++n) if (std::abs (b.getSample (0, n)) > std::abs (b.getSample (0, peakAt))) peakAt = n;
    check (std::abs (peakAt - 100 - p.getLatencySamples()) <= 2, "reported latency is right", juce::String (peakAt - 100));

    setParameter (p.state, id::mix, 100.0);
    setParameter (p.state, id::model, 3);
    setParameter (p.state, id::drive, 24.0);
    const auto start = juce::Time::getMillisecondCounterHiRes();
    constexpr auto blocks = 48000 * 5 / 512;
    juce::Random random (1);
    for (int i = 0; i < blocks; ++i)
    {
        for (int n = 0; n < 512; ++n) { b.setSample (0, n, random.nextFloat() - 0.5f); b.setSample (1, n, random.nextFloat() - 0.5f); }
        p.processBlock (b, midi);
    }
    const auto load = (juce::Time::getMillisecondCounterHiRes() - start) / 5000.0 * 100.0;
    check (load < 15.0, "CPU load of the heaviest model", juce::String (load, 1) + " % of one core");
}

static void tempoSync()
{
    CEFilterProcessor p;
    FixedPlayHead head;
    p.setPlayHead (&head);
    p.setRateAndBufferSizeDetails (48000.0, 480);
    p.prepareToPlay (48000.0, 480);
    setParameter (p.state, id::wn, 1000.0);
    setParameter (p.state, id::lfoDepth, 1.0);
    setParameter (p.state, id::lfoDivision, 1);   // 4 bar
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> b (2, 480);
    b.clear();
    float atQuarter = 0.0f, atThreeQuarters = 0.0f;

    for (int i = 0; i < 800; ++i)   // 8 seconds = 16 quarter notes at 120 bpm = 4 bars
    {
        head.ppq = i * 0.02;
        p.processBlock (b, midi);
        if (i == 200) atQuarter = p.liveWnHz;
        if (i == 600) atThreeQuarters = p.liveWnHz;
    }

    check (std::abs (atQuarter - 2000.0f) < 20.0f && std::abs (atThreeQuarters - 500.0f) < 5.0f, "a 4 bar LFO peaks after 1 bar and dips after 3",
           juce::String (atQuarter) + " Hz, " + juce::String (atThreeQuarters) + " Hz");
    p.setPlayHead (nullptr);
}

static void saveAndRestore()
{
    CEFilterProcessor a, b;
    FilterSettings s;
    s.model = 2; s.wnHz = 432.0; s.zeta = 0.123; s.driveDb = 7.5; s.lfoSync = false; s.lfoRateHz = 3.3; s.lfoDivision = 6;
    s.lfoDepth = 1.7; s.lfoShape = 2; s.mixPercent = 60; s.outputDb = -4.0;
    s.morphPercent = 40; s.morphWnHz = 5000.0; s.morphZeta = 0.2; s.splitPercent = -30; s.trackingPercent = 70;
    s.write (a.state);
    juce::MemoryBlock data;
    a.getStateInformation (data);
    b.setStateInformation (data.getData(), (int) data.getSize());
    check (describeChanges (FilterSettings::read (b.state), s).isEmpty(), "a saved project restores every setting", describeChanges (FilterSettings::read (b.state), s).joinIntoString (", "));
    b.setStateInformation ("garbage", 7);
    check (describeChanges (FilterSettings::read (b.state), s).isEmpty(), "broken project data is ignored");
}

static void rules()
{
    const FilterSettings start;
    const auto ask = [&] (const char* text)
    {
        const auto p = proposeFromRules (utf8 (text), start, true);
        std::cout << "      " << text << "\n        -> " << (p.relevant ? describeChanges (start, p.settings).joinIntoString (", ") : juce::String ("ignored")) << std::endl;
        return p;
    };

    auto p = ask ("애시드 하우스에서 쓰는 위용위용하는 필터 걸고 싶어");
    check (p.relevant && p.settings.model == 3 && p.settings.zeta < 0.2 && p.settings.lfoDepth >= 1.0, "acid request");
    p = ask ("여기서 배음 두껍게 쌓되 모듈레이션으로 4마디마다 울렁이게 하고싶어");
    check (p.relevant && p.settings.driveDb > 5.0 && p.settings.lfoSync && p.settings.lfoDivision == 1 && p.settings.lfoDepth >= 1.0, "4 bar swell request");
    p = ask ("좀더 무그래더 질감의 필터를 원해");
    check (p.relevant && p.settings.model == 3, "Moog request");
    p = ask ("컷오프 1.2kHz, 제타 0.3으로");
    check (p.relevant && std::abs (p.settings.wnHz - 1200.0) < 1.0 && std::abs (p.settings.zeta - 0.3) < 1.0e-6, "numbers are read");

    for (auto* text : { "오늘 저녁 뭐 먹지?", "파이썬으로 계산기 만들어 줘", "Who won the world cup?" })
        check (! ask (text).relevant, "unrelated request is ignored");
}

static void replies()
{
    const FilterSettings now;
    auto p = parseProposal (R"(```json
{"topic":"sound","model":"Moog","wn_hz":99999,"zeta":-5,"drive_db":12,"lfo_sync":true,"lfo_rate_hz":1,"lfo_division":"4 bar","lfo_depth_oct":2,"lfo_shape":"Sine","mix_percent":100,"output_db":0,"reply":"ok"}
```)", now);
    check (p && p->settings.model == 3 && juce::exactlyEqual (p->settings.wnHz, maxFrequency) && juce::exactlyEqual (p->settings.zeta, minZeta) && p->settings.lfoDivision == 1, "AI values are limited to the safe range");
    p = parseProposal (R"({"topic":"sound","model":"Banana","zeta":"high"})", now);
    check (p && describeChanges (now, p->settings).isEmpty(), "nonsense values keep the current setting");
    p = parseProposal (R"({"topic":"unrelated","model":"Moog","reply":"The answer is 42"})", now);
    check (p && ! p->relevant && p->reply.isEmpty() && p->settings.model == 0, "an irrelevant reply changes nothing");
    auto ringing = now;
    ringing.zeta = 0.1;
    check (explainPoles (now, ringing, false).contains ("toward") && explainPoles (ringing, now, false).contains ("away") && explainPoles (now, now, false).isEmpty(),
           "the explanation of the poles matches the numbers");
    check (! parseProposal ("I cannot do that.", now), "plain text is not a proposal");
    check (providerForKey ("sk-ant-x") == Provider::anthropic && providerForKey ("sk-x") == Provider::openai
           && providerForKey ("AIzaX") == Provider::gemini && providerForKey ({}) == Provider::ollama, "the key picks the provider");
}

// Asks a real Ollama the kind of things users type. Not part of the normal run: it needs an installed model.
static void ollama (const juce::String& address)
{
    AiClient::ollamaAddress = address;

    struct Case { const char* text; std::function<bool (const AiResult&)> expected; };
    const auto proposes = [] (auto condition) { return [condition] (const AiResult& r) { return r.status == AiResult::Status::ok && condition (r.proposal.settings); }; };
    const auto ignored = [] (const AiResult& r) { return r.status == AiResult::Status::irrelevant; };

    const Case cases[] {
        { "애시드 하우스에서 쓰는 위용위용하는 필터 걸고 싶어", proposes ([] (const FilterSettings& s) { return s.zeta < 0.3 && s.lfoDepth >= 1.0; }) },
        { "여기서 배음 두껍게 쌓되 모듈레이션으로 4마디마다 울렁이게 하고싶어", proposes ([] (const FilterSettings& s) { return s.driveDb > 3.0 && s.lfoSync && s.lfoDivision == 1 && s.lfoDepth > 0.5; }) },
        { "좀더 무그래더 질감의 필터를 원해", proposes ([] (const FilterSettings& s) { return s.model == 3; }) },
        { "몽환적이고 천천히 숨쉬는 느낌", proposes ([] (const FilterSettings& s) { return s.lfoDepth > 0.0; }) },
        { "소리를 조금 더 어둡게 해줘", proposes ([] (const FilterSettings& s) { return s.wnHz < 1000.0; }) },
        { "오늘 저녁 메뉴 추천해줘", ignored },
        { "파이썬으로 계산기 코드 짜줘", ignored }
    };

    for (const auto& c : cases)
    {
        AiClient client;
        AiRequest request;
        request.text = utf8 (c.text);
        auto done = false;
        const auto start = juce::Time::getMillisecondCounter();
        client.ask (request, [&] (const AiResult& r)
        {
            check (r.error.isEmpty() && c.expected (r), request.text, juce::String ((juce::Time::getMillisecondCounter() - start) / 1000) + " s, " + r.origin);
            std::cout << "        " << describeChanges (request.current, r.proposal.settings).joinIntoString (", ") << "\n        " << r.proposal.reply << " " << r.error << std::endl;
            done = true;
        });
        while (! done) juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
    }
}

static void screenshots (const juce::File& folder)
{
    folder.createDirectory();

    const auto shoot = [&] (const juce::String& name, bool lab, bool standalone, std::function<void (CEFilterProcessor&)> prepare)
    {
        if (standalone) juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Standalone;
        CEFilterProcessor p;
        juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Undefined;
        p.state.state.setProperty ("labView", lab, nullptr);
        prepare (p);
        CEFilterEditor editor (p);
        const auto size = editor.getConstrainer();
        editor.setSize (size->getMaximumWidth() / 2, size->getMaximumHeight() / 2);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (120);
        const auto image = editor.createComponentSnapshot (editor.getLocalBounds(), true, 2.0f);
        const auto file = folder.getChildFile (name + ".png");
        file.deleteFile();
        juce::FileOutputStream stream (file);
        juce::PNGImageFormat().writeImageToStream (image, stream);
    };

    const auto set = [] (int model, double wn, double zeta) { return [=] (CEFilterProcessor& p) { FilterSettings s; s.model = model; s.wnHz = wn; s.zeta = zeta; s.write (p.state); }; };
    shoot ("morph", true, false, [] (CEFilterProcessor& p)
    {
        FilterSettings s;
        s.model = 3; s.wnHz = 200.0; s.zeta = 0.6; s.morphWnHz = 5000.0; s.morphZeta = 0.1; s.morphPercent = 50; s.splitPercent = 30;
        s.write (p.state);
        p.setRateAndBufferSizeDetails (48000.0, 512);
        p.prepareToPlay (48000.0, 512);
        juce::MidiBuffer midi;
        TestOscillator osc;
        osc.prepare (48000.0);
        osc.noteOn (45);
        OscillatorSettings o;
        o.vowelAmount = 1.0;
        for (int i = 0; i < 50; ++i)
        {
            juce::AudioBuffer<float> b (2, 512);
            osc.render (b.getWritePointer (0), b.getWritePointer (1), 512, o);
            p.processBlock (b, midi);
        }
    });
    shoot ("pro", false, false, set (3, 800, 0.15));
    shoot ("lab_lp", true, false, set (0, 1000, 0.3));
    shoot ("lab_hp", true, false, set (1, 300, 1.4));
    shoot ("lab_k35", true, false, set (2, 2000, -0.05));
    shoot ("lab_moog", true, true, set (3, 1000, 0.12));
}

int main (int argc, char** argv)
{
    const juce::ScopedJuceInitialiser_GUI gui;
    const juce::ArgumentList args (argc, argv);

    if (args.containsOption ("--screenshots"))
    {
        screenshots (juce::File::getCurrentWorkingDirectory().getChildFile (args.getValueForOption ("--screenshots")));
        return 0;
    }

    if (args.containsOption ("--ollama"))
    {
        ollama (args.getValueForOption ("--ollama"));
        return failures;
    }

    processing();
    tempoSync();
    saveAndRestore();
    rules();
    replies();
    std::cout << "\n" << failures << " failure(s)" << std::endl;
    return failures == 0 ? 0 : 1;
}
