#pragma once

#include "../dsp/FilterDesign.h"

// What the Lab says about each filter.
namespace cef
{

struct ModelInfo
{
    const char *nameKo, *nameEn, *shortName;
    const char *tagKo, *tagEn;             // one line in the "Other" list
    const char* formula;
    const char *featureKo[3], *featureEn[3];
};

inline const ModelInfo& infoFor (Model model)
{
    static constexpr ModelInfo infos[numModels] {
        { "로우패스", "Lowpass", "LP", "높은 소리를 깎아요", "Cuts the highs",
          "H(s) = ωn² / (s² + 2ζωn·s + ωn²)",
          { "적분기(1/s) 두 개를 이은 끝에서 소리를 꺼내요. ωn 위로 1옥타브마다 12 dB씩 작아져요.",
            "극점은 2개, 영점은 없어요. ζ가 작아지면 극점이 허수축에 다가가고 ωn에서 봉우리가 솟아요.",
            "포화가 없는 순수한 선형 필터라 깨끗해요. 그래서 자기발진은 못 해요." },
          { "Two integrators (1/s) in a row, taken at the end. 12 dB less per octave above wn.",
            "Two poles, no zeros. As zeta shrinks the poles near the imaginary axis and a peak rises at wn.",
            "Purely linear, so it stays clean and cannot self-oscillate." } },
        { "하이패스", "Highpass", "HP", "낮은 소리를 깎아요", "Cuts the lows",
          "H(s) = s² / (s² + 2ζωn·s + ωn²)",
          { "로우패스와 극점이 똑같아요. 첫 적분기 앞에서 소리를 꺼내는 것만 달라요.",
            "원점에 영점(동그라미)이 2개 있어요. 영점 가까이의 주파수는 사라지니 낮은 소리가 깎여요.",
            "저음을 비워 킥과 베이스 자리를 만들 때 써요." },
          { "The same poles as the lowpass. Only the tap differs: before the first integrator.",
            "Two zeros at the origin. Frequencies close to a zero vanish, so the lows go.",
            "Use it to clear room for kick and bass." } },
        { "K35", "K35", "K35", "MS-20 계열. 거칠고 공격적이에요", "MS-20 style, rough and aggressive",
          "H(s) = ωn² / (s² + (2 − K)ωn·s + ωn²),   ζ = 1 − K/2",
          { "1차 필터 두 개의 차이(밴드패스)를 K배 해서 되먹여요. ωn 근처만 되돌아와 울림이 날카로워요.",
            "극점은 2개뿐이고 반원을 따라 움직여요. K = 2에서 허수축에 닿아 스스로 울어요.",
            "되먹임이 합쳐지는 곳에 포화(tanh)가 있어요. 울림이 클수록 파형이 찌그러져 비명처럼 들려요." },
          { "The difference of two one-pole stages (a bandpass) is fed back K times, so only the area around wn returns.",
            "Just two poles, moving along a half circle. At K = 2 they reach the imaginary axis and it sings.",
            "The saturator sits where the feedback joins, so strong resonance bends the wave into a scream." } },
        { "무그 래더", "Moog ladder", "Moog", "둥글고 두꺼운 24 dB/oct", "Round and thick, 24 dB/oct",
          "H(s) = 1 / ((1 + s/ωc)⁴ + K)",
          { "똑같은 1차 필터 4단을 사다리처럼 쌓고, 끝에서 처음으로 K만큼 빼며 되먹여요.",
            "극점 4개가 한 점에서 출발해 X자로 퍼져요. 오른쪽 두 개가 K = 4에서 허수축에 닿아요.",
            "로우패스보다 두 배 가파르게(24 dB/oct) 깎아요. K를 올리면 저음도 1/(1+K)로 함께 작아지는 게 무그의 버릇이에요." },
          { "Four equal one-pole stages stacked like a ladder; the end is subtracted K times at the start.",
            "Four poles leave one point in an X. The right two reach the imaginary axis at K = 4.",
            "Twice as steep as the lowpass (24 dB/oct). Raising K also lowers the bass to 1/(1+K), a Moog trademark." } },
        { "밴드패스", "Bandpass", "BP", "ωn 근처만 남겨요", "Keeps only the area around wn",
          "H(s) = 2ζωn·s / (s² + 2ζωn·s + ωn²)",
          { "로우패스·하이패스와 극점이 같고, 적분기 두 개의 사이에서 소리를 꺼내요.",
            "원점에 영점이 1개 있어서 낮은 쪽과 높은 쪽이 1옥타브마다 6 dB씩 고르게 깎여요.",
            "ωn에서는 늘 0 dB예요. ζ가 작을수록 통과하는 폭(2ζωn)이 좁아져 전화기 소리처럼 돼요." },
          { "The same poles as LP and HP, taken between the two integrators.",
            "One zero at the origin: both sides fall by 6 dB per octave.",
            "Always 0 dB at wn. Smaller zeta narrows the band (2 zeta wn), like a telephone." } },
        { "노치", "Notch", "Notch", "ωn만 콕 집어 없애요", "Removes exactly wn",
          "H(s) = (s² + ωn²) / (s² + 2ζωn·s + ωn²)",
          { "로우패스와 하이패스를 더한 거예요. ωn에서는 둘의 위상이 정반대라 서로 지워져요.",
            "영점 2개가 허수축 위 ±jωn에 있어요. 그 주파수는 정확히 0이 돼요.",
            "ζ가 작으면 극점이 영점에 붙어 아주 좁은 홈만 남아요. LFO로 ωn을 움직이면 페이저처럼 들려요." },
          { "Lowpass plus highpass. At wn they are in opposite phase and cancel.",
            "Two zeros on the imaginary axis at +/-j wn: that frequency becomes exactly zero.",
            "Small zeta puts the poles next to the zeros and leaves a thin slot. Sweep wn with the LFO for a phaser feel." } },
        { "다이오드 래더", "Diode ladder", "Diode", "TB-303 계열. 애시드의 '삑삑' 소리", "TB-303 style acid squelch",
          "H(s) = (1 + K/2) / (x⁴ + 6.73x³ + 14.1x² + 9.51x + 1 + K),   x = s/ωc",
          { "무그처럼 4단이지만 다이오드라서 이웃한 단끼리 서로 영향을 줘요(양방향 화살표).",
            "그래서 극점 4개가 한 점에 모이지 못하고 실수축에 흩어져 출발해요. 허수축에는 K = 17에서야 닿아요.",
            "완만하게 꺾이다가 울림이 커지면 고무처럼 쫀득한 소리가 나요. 저음은 1 + K/2로 채워 뒀어요." },
          { "Four stages like the Moog, but with diodes, so neighbours load each other (double arrows).",
            "The poles therefore start spread out on the real axis and only reach the imaginary axis at K = 17.",
            "A soft knee, then a rubbery squelch as resonance grows. The bass is made up by 1 + K/2." } },
        { "K35 하이패스", "K35 highpass", "K35 HP", "MS-20의 앞단. 얇고 날카로워요", "The MS-20's first filter, thin and sharp",
          "H(s) = s² / (s² + (2 − K)ωn·s + ωn²),   ζ = 1 − K/2",
          { "K35와 같은 되먹임 고리에 1차 하이패스 두 개를 넣었어요.",
            "극점은 K35와 똑같이 움직이고 원점에 영점 2개가 더해져 저음이 깎여요.",
            "되먹임 안의 포화 덕분에 울림이 커져도 터지지 않고 거칠게 찌그러져요." },
          { "The K35 loop around two one-pole highpasses.",
            "The poles move exactly as in the K35; two zeros at the origin remove the lows.",
            "Saturation in the loop keeps strong resonance rough but bounded." } },
        { "콤", "Comb", "Comb", "빗살 모양. 줄을 튕긴 듯 금속성이에요", "Teeth like a comb, metallic, string-like",
          "H(s) = 1 / (1 − K·e^(−sT)),   T = 1/ωc",
          { "소리를 시간 T만큼 늦춰 K배로 되먹여요. 메아리가 아주 빨리 반복되는 셈이에요.",
            "지연 때문에 극점이 무한히 많아요. 모두 같은 세로줄에 서고, 1/T 간격으로 늘어서요.",
            "극점마다 봉우리가 하나씩 생겨 빗살이 돼요. K가 1에 가까우면 줄을 튕긴 것처럼 음정이 들려요." },
          { "The sound returns after a time T, K times as loud: an echo so fast it becomes a tone.",
            "The delay makes infinitely many poles, all on one vertical line, 1/T apart.",
            "Every pole adds a peak, hence the comb. With K near 1 you hear a pitch, like a plucked string." } }
    };

    return infos[(size_t) model];
}

// Order of the buttons. The common three are always visible, the rest is behind "Other".
inline constexpr Model mainModels[] { Model::lowpass, Model::highpass, Model::bandpass };
inline constexpr Model otherModels[] { Model::k35, Model::moog, Model::diode, Model::k35Highpass, Model::notch, Model::comb };

} // namespace cef
