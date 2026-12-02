# Quicksilver — working notes

Keep this current; it is the hand-over document if context is lost.

## Environment
- Ubuntu 24.04, g++ 13.3, cmake 3.28, ninja, ccache. JUCE 9.0.6 cloned at
  /opt/deps/JUCE (pass -DFETCHCONTENT_SOURCE_DIR_JUCE=/opt/deps/JUCE).
- pluginval 1.0.4 binary at /opt/deps/pv/pluginval (run under xvfb-run -a).
- Python 3 with numpy/scipy/matplotlib for tools/analyze.py.
- Build: cmake -S . -B build -G Ninja -DFETCHCONTENT_SOURCE_DIR_JUCE=/opt/deps/JUCE
         -DCMAKE_CXX_COMPILER_LAUNCHER=ccache && cmake --build build

## Decisions
- Name stays "Quicksilver"; company "Meniscus Audio"; codes Mnsc/Qslv.
- Zero-latency design (no look-ahead limiter).
- Blob UI is software-rendered (metaball field on a coarse grid, per-pixel
  shading), not OpenGL: JUCE 9 uses EGL on Linux and GL-in-plugin is fragile.
- Pitch quantise = interval quantise (no input pitch tracking); resonator is
  tuned to absolute notes.
- Macros are neutral at 0.5 and modulate detail params (see Params.cpp).

## Status
- [x] Scaffold, pass-through, pluginval sanity
- [ ] DSP engine (see DESIGN.md)
- [ ] Offline harness + analysis
- [ ] UI
- [ ] Presets
- [ ] README

## Next
