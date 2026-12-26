# CEFilter

A synthesizer filter you control the way a control engineer would: with natural frequency (ωn), damping ratio (ζ), loop gain (K) and the poles themselves, instead of only "cutoff" and "resonance".

VST3 effect for any DAW, plus a standalone app with a small oscillator. Free and open source.

![Lab view](docs/lab.png)

## Motivation
When I took a control engineering class, I learned that low-pass and high-pass filters, which are used in synthesizers, are also core concepts in control engineering.

So I want to make a synthesizer filter that is closely tied to control engineering so that music and engineering students can get interested in each other's fields.

## Features
- **Four models**

  | Model | Poles | Transfer function | Self-oscillation |
  |---|---|---|---|
  | Lowpass | 2 | ωn² / (s² + 2ζωn·s + ωn²) | no, poles stop at ζ = 0.02 |
  | Highpass | 2 | s² / (s² + 2ζωn·s + ωn²) | no, poles stop at ζ = 0.02 |
  | K35 | 2 | ωn² / (s² + (2 − K)ωn·s + ωn²), ζ = 1 − K/2 | from K = 2 |
  | Moog ladder | 4 | 1 / ((1 + s/ωc)⁴ + K) | from K = 4 |

- **Pro view** for making music: response curve, knobs, tempo-synced LFO.
- **Lab view** for learning: drag the poles on the s-plane, see the barrier they must not cross, the root locus, magnitude, phase, step response and the equation with live numbers.
- **Morph**: store a second pole position B and glide between A and B. Damping always stays between its two ends, so every position in between is stable.
- **Residual**: an observer predicts the incoming sound with an all-pole model. Lean toward the predicted part (body) or the residual (attack, noise). Observer gain L sets how fast it follows. On sustained saw-like sounds the pitch pulses also land in the residual, which makes that side buzzy.
- **AI prompt**: describe a sound, get a proposal, press Apply or Undo. Uses [Ollama](https://ollama.com) on your own PC, or Claude / OpenAI / Gemini with your API key. Works in a simpler keyword mode without any AI. Requests that are not about the filter are ignored. The key is stored in the Windows Credential Manager, never in a project file.
- Korean and English.
- [`matlab/cefilter.m`](matlab/cefilter.m): the same four filters in plain MATLAB, no toolbox needed.

## Download
Open the newest run under [Actions > Build](../../actions/workflows/build.yml) and download **CEFilter-Windows**. Installation steps (Korean) are in `INSTALL_KO.txt`.

## How it follows the theory
Every model is set by the ωn and ζ of its dominant pole pair, s = ωn(−ζ ± j√(1−ζ²)). For the ladder that means solving for K: with c = ζ/√(1−ζ²) and r = 1/(1+c), K = 4r⁴ and ωc = ωn/√((1−r)²+r²).

The audio code discretises these models with the trapezoidal rule and zero-delay feedback, prewarped at ωn. `tests/DspTests.cpp` measures the running filter and compares it with H(s).

K35 and Moog contain tanh saturators, so past the imaginary axis they settle into a steady tone instead of growing without limit. The linear models have no such safety net, which is why their barrier sits just left of the axis.

## Build
Needs CMake 3.22+ and a C++20 compiler (Visual Studio 2022 on Windows). JUCE 9 is downloaded automatically.
```
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release
```

## Roadmap
- [x] Filter models, Pro / Lab views, AI prompt, standalone app
- [x] Morph and Residual
- [ ] Residual without pitch buzz (long-term predictor)

`experiments/` and `matlab/one_pole_lowpass.m` hold the first-order studies this project started from (`pip install -r requirements.txt`).

## License
[AGPL-3.0](LICENSE), which is what the free version of [JUCE](https://juce.com) requires. The embedded font is a subset of [Pretendard](https://github.com/orioncactus/pretendard) under the SIL Open Font License.
