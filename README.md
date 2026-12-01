# Pole-based Plugin
A synthesizer filter plugin with Residual and Morph function. It has Pro/Lab mode switch so that a user can use this plugin both as a practical filter and an educational tool.

## Motivation
When I took a control engineering class, I learned that low-pass and high-pass filters, which are used in synthesizers, are also core concepts in control engineering.

So I want to make a synthesizer filter that is closely tied to control engineering so that music and engineering students can get interested in each other's fields.

## Roadmap
- [x] 1. Project setup
- [ ] 2. First-order system
- [ ] 3. Second-order resonator
- [ ] 4. LPC system identification
- [ ] 5. Observer & residual
- [ ] 6. LSF morph

## Setup (Windows)
```
git clone https://github.com/gyeonghunchoi/Pole-based-plugin.git
cd Pole-based-plugin
python -m venv .venv
.venv\Scripts\activate
pip install -r requirements.txt
```