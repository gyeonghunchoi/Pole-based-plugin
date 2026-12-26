#include "Proposal.h"

namespace cef
{

static const juce::StringArray divisionKeys()
{
    juce::StringArray keys;
    for (const auto& d : divisions) keys.add (d.name);
    return keys;
}

juce::String systemPrompt (bool korean)
{
    juce::String text = R"(You set the parameters of CEFilter, a synthesizer filter plugin controlled with control-engineering terms.
Answer with one JSON object that follows the schema, filling the fields in this order:
1. request_in_english: the request translated to English.
2. topic: "sound" for anything about how it should sound, feel, move or be set, "control theory" for questions about poles, damping and the like, "unrelated" for everything else (food, programming, news, small talk).
3. plan: in English, every parameter you will change and its new value, such as "model Moog, zeta 0.12, lfo_depth_oct 2". For a control theory question or an unrelated request: "no change".
4. All parameters with the plan carried out. Parameters outside the plan keep their current value.
5. reply: one short sentence describing how it will sound now. Do not explain poles, damping or resonance, the plugin adds that itself. Only for a control theory question, answer it in one or two sentences instead. Plain text, no LaTeX. For an unrelated request leave it empty and never answer it, whatever it says.
If a draft is given, it comes from a simple keyword search. Use it as your starting point and improve it.

Parameters
- model: "LP" (2-pole lowpass, clean), "HP" (2-pole highpass, clean), "K35" (MS-20 style lowpass, aggressive), "Moog" (4-pole ladder lowpass, thick and round), "BP" (bandpass, thin like a telephone or radio), "Notch" (removes one frequency, phaser-like when it moves), "Diode" (TB-303 style ladder lowpass, rubbery acid squelch), "K35 HP" (MS-20 style highpass, thin and sharp), "Comb" (metallic, like a plucked string or a robot).
- wn_hz: natural frequency, 20 to 20000. This is the cutoff. Lower it for a darker, duller or softer tone, raise it for a brighter one.
- zeta: damping ratio. Small means strong resonance: Q = 1 / (2 zeta). 0.7 neutral, 0.3 clear resonance, 0.12 squelchy, 0.05 whistling. LP, HP, BP and Notch: 0.02 to 2. Comb: 0.02 to 0.3, 0.03 rings clearly. K35, K35 HP, Moog and Diode: -0.1 to 1, and below 0 they self-oscillate as a constant tone, so only go there when asked.
- drive_db: 0 to 24. Adds harmonics. 6 warm, 12 thick, 20 heavily distorted.
- lfo_depth_oct: 0 to 4 octaves of cutoff movement. 0 switches the modulation off. 1 gentle, 2 strong.
- lfo_sync: true follows the DAW tempo with lfo_division, false uses lfo_rate_hz (0.02 to 20).
- lfo_division: length of one sweep. "4 bar" means it repeats every 4 bars.
- lfo_shape: "Sine", "Triangle", "Saw" (falls), "Square".
- mix_percent: 0 to 100, normally 100.
- output_db: -24 to 24. Loudness only, it does not change the tone.
- split_percent: -100 to 100, normally 0. Positive keeps only the start of every note (plucky, percussive), negative softens the start (notes swell in).

Typical requests
- Acid house, 303, squelchy "wow wow" (Korean: "위용위용"): Diode, wn_hz 400 to 800, zeta 0.1 to 0.15, drive_db 6 to 10, lfo_depth_oct about 2, lfo_sync true, lfo_division "1/4" or "1/2".
- Slow swell every 4 bars (Korean: "4마디마다 울렁이게"): lfo_sync true, lfo_division "4 bar", lfo_depth_oct 1.5 to 2.
- Thicker harmonics (Korean: "배음 두껍게"): raise drive_db.

Example
Current settings: model LP, wn_hz 2000, zeta 0.7, everything else off. Request: "like hearing it underwater"
{"request_in_english":"like hearing it underwater","topic":"sound","plan":"wn_hz 350, zeta 0.5, lfo_depth_oct 0.4, lfo_division 2 bar","model":"LP","wn_hz":350,"zeta":0.5,"drive_db":0,"lfo_sync":true,"lfo_rate_hz":1,"lfo_division":"2 bar","lfo_depth_oct":0.4,"lfo_shape":"Sine","mix_percent":100,"output_db":0,"split_percent":0,"reply":"..."}

)";

    return text + (korean ? "Write the reply in Korean." : "Write the reply in English.");
}

static juce::var toJson (const FilterSettings& s)
{
    auto* object = new juce::DynamicObject();
    object->setProperty ("model", modelNames[s.model]);
    object->setProperty ("wn_hz", juce::roundToInt (s.wnHz));
    object->setProperty ("zeta", std::round (s.zeta * 1000.0) / 1000.0);
    object->setProperty ("drive_db", std::round (s.driveDb * 10.0) / 10.0);
    object->setProperty ("lfo_sync", s.lfoSync);
    object->setProperty ("lfo_rate_hz", std::round (s.lfoRateHz * 100.0) / 100.0);
    object->setProperty ("lfo_division", divisionKeys()[s.lfoDivision]);
    object->setProperty ("lfo_depth_oct", std::round (s.lfoDepth * 100.0) / 100.0);
    object->setProperty ("lfo_shape", lfoShapeNames[s.lfoShape]);
    object->setProperty ("mix_percent", juce::roundToInt (s.mixPercent));
    object->setProperty ("output_db", std::round (s.outputDb * 10.0) / 10.0);
    object->setProperty ("split_percent", juce::roundToInt (s.splitPercent));
    return object;
}

juce::String userPrompt (const juce::String& request, const FilterSettings& current, const Proposal& draft, bool korean)
{
    return "Current settings: " + juce::JSON::toString (toJson (current), true)
         + "\nRequest: " + juce::JSON::toString (juce::var (request), true)
         + (draft.relevant ? "\nDraft: " + juce::JSON::toString (toJson (draft.settings), true) : juce::String())
         + (korean ? "\nWrite \"reply\" in Korean." : "\nWrite \"reply\" in English.");
}

juce::var proposalSchema()
{
    auto* properties = new juce::DynamicObject();
    juce::Array<juce::var> required;

    const auto add = [&] (const char* name, const char* type, const juce::StringArray& options = {})
    {
        auto* property = new juce::DynamicObject();
        property->setProperty ("type", type);

        if (! options.isEmpty())
        {
            juce::Array<juce::var> values;
            for (const auto& o : options) values.add (o);
            property->setProperty ("enum", values);
        }

        properties->setProperty (name, property);
        required.add (name);
    };

    // The order matters: small models only get the numbers right after writing down what they plan to do.
    add ("request_in_english", "string");
    add ("topic", "string", { "sound", "control theory", "unrelated" });
    add ("plan", "string");
    add ("model", "string", modelNames);
    add ("wn_hz", "number");
    add ("zeta", "number");
    add ("drive_db", "number");
    add ("lfo_sync", "boolean");
    add ("lfo_rate_hz", "number");
    add ("lfo_division", "string", divisionKeys());
    add ("lfo_depth_oct", "number");
    add ("lfo_shape", "string", lfoShapeNames);
    add ("mix_percent", "number");
    add ("output_db", "number");
    add ("split_percent", "number");
    add ("reply", "string");

    auto* schema = new juce::DynamicObject();
    schema->setProperty ("type", "object");
    schema->setProperty ("properties", properties);
    schema->setProperty ("required", required);
    schema->setProperty ("additionalProperties", false);
    return schema;
}

std::optional<Proposal> parseProposal (const juce::String& text, const FilterSettings& current)
{
    const auto start = text.indexOfChar ('{');
    const auto end = text.lastIndexOfChar ('}');

    if (start < 0 || end <= start)
        return {};

    const auto json = juce::JSON::parse (text.substring (start, end + 1));

    if (! json.isObject() || ! json["topic"].isString())
        return {};

    Proposal p;
    p.relevant = json["topic"].toString() != "unrelated";
    p.settings = current;

    if (! p.relevant)
        return p;

    const auto number = [&json] (const char* name, double& destination)
    {
        const auto v = json[name];
        if (v.isDouble() || v.isInt() || v.isInt64()) destination = v;
    };

    const auto choice = [&json] (const char* name, const juce::StringArray& options, int& destination)
    {
        const auto index = options.indexOf (json[name].toString().trim(), true);
        if (index >= 0) destination = index;
    };

    auto& s = p.settings;
    choice ("model", modelNames, s.model);
    number ("wn_hz", s.wnHz);
    number ("zeta", s.zeta);
    number ("drive_db", s.driveDb);
    if (json["lfo_sync"].isBool()) s.lfoSync = json["lfo_sync"];
    number ("lfo_rate_hz", s.lfoRateHz);
    choice ("lfo_division", divisionKeys(), s.lfoDivision);
    number ("lfo_depth_oct", s.lfoDepth);
    choice ("lfo_shape", lfoShapeNames, s.lfoShape);
    number ("mix_percent", s.mixPercent);
    number ("output_db", s.outputDb);
    number ("split_percent", s.splitPercent);
    s.limit();
    p.reply = json["reply"].toString().trim().substring (0, 400);
    return p;
}

// The number written directly in front of one of the given units, e.g. "1.2khz" or "4마디".
static std::optional<double> numberBefore (const juce::String& text, const juce::StringArray& units)
{
    for (const auto& unit : units)
        for (int at = text.indexOf (unit); at > 0; at = text.indexOf (at + 1, unit))
        {
            const auto before = text.substring (0, at).trimEnd();
            auto start = before.length();
            while (start > 0 && juce::String ("0123456789.").containsChar (before[start - 1])) --start;
            if (start < before.length()) return before.substring (start).getDoubleValue();
        }

    return {};
}

static std::optional<double> numberAfter (const juce::String& text, const juce::StringArray& words)
{
    for (const auto& word : words)
        if (const auto at = text.indexOf (word); at >= 0)
        {
            const auto rest = text.substring (at + word.length()).trimCharactersAtStart (juce::String::fromUTF8 (" =:를을은는로"));
            if (rest.isNotEmpty() && juce::String ("0123456789.").containsChar (rest[0])) return rest.getDoubleValue();
        }

    return {};
}

Proposal proposeFromRules (const juce::String& request, const FilterSettings& current, bool korean)
{
    const auto text = request.toLowerCase();
    const auto has = [&text] (std::initializer_list<const char*> words)
    {
        return std::any_of (words.begin(), words.end(), [&] (const char* w) { return text.contains (utf8 (w)); });
    };

    Proposal p;
    p.settings = current;
    auto& s = p.settings;
    juce::StringArray notes;

    const auto note = [&] (const char* ko, const char* en) { notes.add (utf8 (korean ? ko : en)); p.relevant = true; };
    const auto less = has ({ "줄여", "줄이", "낮춰", "낮추", "약하게", "덜 ", "빼", "less", "reduce", "lower", "decrease" });

    if (has ({ "애시드", "애씨드", "acid", "303", "위용", "squelch", "wow wow" }))
    {
        s.model = 6; s.wnHz = 500.0; s.zeta = 0.12; s.driveDb = juce::jmax (s.driveDb, 8.0);
        s.lfoSync = true; s.lfoDivision = 5; s.lfoDepth = 2.0; s.lfoShape = 0;
        note ("TB-303 계열 다이오드 래더의 극점을 허수축 가까이(ζ 0.12) 두어 삑삑거리게 하고, LFO로 ωn을 박자마다 흔들어요.",
              "Puts the poles of the 303 style diode ladder close to the imaginary axis (zeta 0.12) so it squelches, and sweeps wn every beat.");
    }

    if (has ({ "무그", "래더", "moog", "ladder" }))
    {
        if (s.model != 3) s.zeta = juce::jmin (s.zeta, 0.35);
        s.model = 3;
        note ("극점 4개짜리 무그 래더로 바꿔 24 dB/oct로 둥글고 두껍게 깎아요.", "Switches to the 4-pole Moog ladder: a rounder, thicker 24 dB/oct slope.");
    }
    else if (has ({ "k35", "ms-20", "ms20", "korg", "코르그" }))
    {
        s.model = has ({ "하이패스", "하이 패스", "highpass", "high pass", "high-pass" }) ? 7 : 2;
        note ("K35로 바꿔요. 피드백 안에서 포화가 일어나 거칠어져요.", "Switches to K35, whose feedback loop saturates and turns rough.");
    }
    else if (has ({ "다이오드", "diode" }))
    {
        s.model = 6;
        note ("TB-303 계열 다이오드 래더로 바꿔요. 울림이 커지면 쫀득하게 삑삑거려요.", "Switches to the 303 style diode ladder, which squelches as the resonance grows.");
    }
    else if (has ({ "밴드패스", "밴드 패스", "bandpass", "band pass", "band-pass", "전화기", "라디오", "telephone", "radio" }))
    {
        s.model = 4;
        note ("밴드패스로 바꿔 ωn 근처만 남겨요.", "Switches to the bandpass, which keeps only the area around wn.");
    }
    else if (has ({ "노치", "notch", "페이저", "phaser" }))
    {
        s.model = 5;
        note ("노치로 바꿔 ωn만 지워요. LFO로 움직이면 페이저처럼 들려요.", "Switches to the notch, which removes wn. Moved by the LFO it sounds like a phaser.");
    }
    else if (has ({ "콤 필터", "콤필터", "comb", "금속", "메탈릭", "로봇", "metallic", "robot" }))
    {
        s.model = 8;
        s.zeta = 0.03;
        note ("콤 필터로 바꿔 줄을 튕긴 듯한 금속성 울림을 만들어요.", "Switches to the comb for a metallic, string-like ring.");
    }
    else if (has ({ "하이패스", "하이 패스", "highpass", "high pass", "high-pass", "저음 빼", "저음을 빼", "저역 컷" }))
    {
        s.model = 1;
        note ("하이패스로 바꿔 ωn 아래를 깎아요.", "Switches to the highpass, cutting below wn.");
    }
    else if (has ({ "로우패스", "로우 패스", "lowpass", "low pass", "low-pass" }))
    {
        s.model = 0;
        note ("깨끗한 2차 로우패스로 바꿔요.", "Switches to the clean 2-pole lowpass.");
    }

    if (has ({ "배음", "두껍", "두꺼", "따뜻", "거칠", "드라이브", "새츄", "harmonic", "thick", "fat", "warm", "dirty", "drive", "saturat" }))
    {
        s.driveDb += less ? -6.0 : has ({ "살짝", "조금", "slight", "a bit" }) ? 4.0 : 9.0;
        note (less ? "Drive를 낮춰 배음을 줄여요." : "Drive를 올려 배음을 더해요.", less ? "Lowers Drive for fewer harmonics." : "Raises Drive to add harmonics.");
    }

    if (has ({ "어택", "타격", "톡톡", "또렷", "attack", "punch", "잔차", "residual" }))
    {
        s.splitPercent += less ? -40.0 : 40.0;
        note (less ? "관측기가 예측한 울림 쪽으로 옮겨 음이 부드럽게 시작해요." : "관측기가 예측하지 못한 잔차, 즉 음의 시작을 더 남겨 또렷하게 해요.",
              less ? "Leans toward the part the observer can predict, so notes start softly." : "Keeps more of the residual, the start of each note that the observer cannot predict.");
    }

    const auto bars = numberBefore (text, { utf8 ("마디"), "bar" });

    if (bars || has ({ "울렁", "모듈레이션", "lfo", "워블", "wobble", "modulat", "sweep", "스윕", "움직", "출렁" }))
    {
        if (less && ! bars)
        {
            s.lfoDepth *= 0.5;
            note ("LFO 깊이를 절반으로 줄여요.", "Halves the LFO depth.");
        }
        else
        {
            s.lfoDepth = juce::jmax (s.lfoDepth, 1.5);
            s.lfoSync = true;
            if (bars) s.lfoDivision = *bars >= 6.0 ? 0 : *bars >= 3.0 ? 1 : *bars >= 1.5 ? 2 : 3;
            note (bars ? "LFO를 마디에 맞춰 극점이 천천히 오가게 해요." : "LFO로 극점을 계속 움직여요.",
                  bars ? "Locks the LFO to the bars so the poles travel slowly back and forth." : "Keeps the poles moving with the LFO.");
        }
    }

    if (const auto zeta = numberAfter (text, { utf8 ("제타"), utf8 ("크사이"), utf8 ("감쇠비"), utf8 ("ζ"), "zeta", "damping" }))
    {
        s.zeta = *zeta;
        note ("ζ를 말씀하신 값으로 맞춰요.", "Sets zeta to the value you gave.");
    }
    else if (has ({ "레조넌스", "레조", "공진", "resonan", "휘파람", "whistl" }))
    {
        s.zeta = less ? juce::jmax (0.1, s.zeta * 1.8) : juce::jmax (0.04, s.zeta * 0.45);
        note (less ? "ζ를 키워 극점을 허수축에서 멀리 보내 울림을 줄여요." : "ζ를 줄여 극점을 허수축 쪽으로 옮겨 더 울리게 해요.",
              less ? "Raises zeta, moving the poles away from the imaginary axis for less ringing." : "Lowers zeta, moving the poles toward the imaginary axis so it rings more.");
    }

    if (const auto khz = numberBefore (text, { "khz", "k hz" }))
    {
        s.wnHz = *khz * 1000.0;
        note ("ωn을 말씀하신 주파수로 맞춰요.", "Sets wn to the frequency you gave.");
    }
    else if (const auto hz = numberBefore (text, { "hz" }))
    {
        s.wnHz = *hz;
        note ("ωn을 말씀하신 주파수로 맞춰요.", "Sets wn to the frequency you gave.");
    }
    else if (has ({ "어둡", "어두", "먹먹", "dark", "muffl" }))
    {
        s.wnHz *= 0.45;
        note ("ωn을 낮춰 고음을 더 깎아요.", "Lowers wn to cut more highs.");
    }
    else if (has ({ "밝게", "밝은", "환하", "bright", "open up" }))
    {
        s.wnHz *= 2.2;
        note ("ωn을 높여 고음을 열어요.", "Raises wn to open up the highs.");
    }

    s.limit();
    p.reply = notes.joinIntoString (" ");
    return p;
}

juce::String explainPoles (const FilterSettings& before, const FilterSettings& after, bool korean)
{
    const auto a = FilterDesign::make ((Model) before.model, before.wnHz, before.zeta);
    const auto b = FilterDesign::make ((Model) after.model, after.wnHz, after.zeta);
    const auto say = [korean] (const char* ko, const char* en) { return utf8 (korean ? ko : en); };

    if (b.zeta < 0.0 && a.zeta >= 0.0)  return say ("극점이 허수축을 넘어가 스스로 계속 울려요.", "The poles cross the imaginary axis, so it keeps ringing by itself.");
    if (b.zeta < a.zeta - 0.02)         return say ("ζ가 작아져 극점이 허수축 쪽으로 돌아가고, 더 울려요.", "Smaller zeta turns the poles toward the imaginary axis, so it rings more.");
    if (b.zeta > a.zeta + 0.02)         return say ("ζ가 커져 극점이 허수축에서 멀어지고, 덜 울려요.", "Larger zeta turns the poles away from the imaginary axis, so it rings less.");
    if (b.wnHz < a.wnHz * 0.97)         return say ("ωn이 작아져 극점이 원점에 가까워져요.", "Smaller wn brings the poles closer to the origin.");
    if (b.wnHz > a.wnHz * 1.03)         return say ("ωn이 커져 극점이 원점에서 멀어져요.", "Larger wn moves the poles away from the origin.");
    return {};
}

juce::StringArray describeChanges (const FilterSettings& a, const FilterSettings& b)
{
    juce::StringArray changes;
    const auto arrow = utf8 (" → ");

    const auto add = [&] (const juce::String& name, const juce::String& before, const juce::String& after)
    {
        if (before != after) changes.add (name + " " + before + arrow + after);
    };

    const auto hz = [] (double v) { return v >= 1000.0 ? juce::String (v / 1000.0, 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz"; };
    const auto onOff = [] (bool v) { return juce::String (v ? "on" : "off"); };

    add ("Model", modelNames[a.model], modelNames[b.model]);
    add (utf8 ("ωn"), hz (a.wnHz), hz (b.wnHz));
    add (utf8 ("ζ"), juce::String (a.zeta, 2), juce::String (b.zeta, 2));
    add ("Drive", juce::String (a.driveDb, 1), juce::String (b.driveDb, 1) );
    add ("LFO Depth", juce::String (a.lfoDepth, 1), juce::String (b.lfoDepth, 1));
    add ("Sync", onOff (a.lfoSync), onOff (b.lfoSync));

    if (b.lfoSync) add ("LFO", divisions[(size_t) a.lfoDivision].name, divisions[(size_t) b.lfoDivision].name);
    else           add ("LFO", juce::String (a.lfoRateHz, 2) + " Hz", juce::String (b.lfoRateHz, 2) + " Hz");

    add ("Shape", lfoShapeNames[a.lfoShape], lfoShapeNames[b.lfoShape]);
    add ("Mix", juce::String (juce::roundToInt (a.mixPercent)) + "%", juce::String (juce::roundToInt (b.mixPercent)) + "%");
    add ("Output", juce::String (a.outputDb, 1), juce::String (b.outputDb, 1));
    add ("Morph", juce::String (juce::roundToInt (a.morphPercent)) + "%", juce::String (juce::roundToInt (b.morphPercent)) + "%");
    add ("B", hz (a.morphWnHz) + utf8 (" ζ ") + juce::String (a.morphZeta, 2), hz (b.morphWnHz) + utf8 (" ζ ") + juce::String (b.morphZeta, 2));
    add ("Split", juce::String (juce::roundToInt (a.splitPercent)), juce::String (juce::roundToInt (b.splitPercent)));
    add ("Tracking", juce::String (juce::roundToInt (a.trackingPercent)), juce::String (juce::roundToInt (b.trackingPercent)));
    return changes;
}

} // namespace cef
