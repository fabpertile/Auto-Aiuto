# AUTO AIUTO — engineering prototype

**Developer:** Fabio Pertile  
**Target host:** Steinberg Nuendo 15  
**Framework:** JUCE 8.0.6 / C++17  
**Format:** macOS universal VST3

## Design intent
AUTO AIUTO analyses eight microphone feeds and generates independent control data for Nuendo's eight native track volume automation lanes. It does **not** record audio, mix audio, or process the audible signal. The analysis inputs must be sourced pre-fader/pre-automation so generated fader moves cannot alter detector readings.

## Prototype currently in this repository
- Eight-channel discrete audio input bus; no audio output bus.
- Envelope-based activity measurement and a preliminary gain-sharing calculation.
- Provisional MIDI CC output: CC 20–27 on MIDI channel 1.
- MIDI output is disabled by default; enable it using **SEND AUTOMATION MIDI**.
- Attack, release, threshold and maximum attenuation controls.
- Dark interface with eight activity meters.

## Not yet production-ready
This is the first code scaffold, not a finished automixer and not yet proven to write Nuendo automation. The gain law and ballistics need refinement and tests. The CC-to-Nuendo fader mapping must be calibrated in Nuendo 15, including the correct routing from a VST3 MIDI output to the control surface/MIDI Remote automation workflow. Host acceptance of an eight-channel input-only VST3 that emits MIDI must also be verified. Do not arm this on a live session until the mapping and safe-state behaviour have been tested.

**EUCON is not implemented.** Its suitability for a third-party virtual surface remains a separate investigation. Mackie Control and a standalone MIDI/IAC bridge are alternative integration routes.

## Build
GitHub Actions builds the macOS VST3 using the JUCE 8.0.6 tag. Download the `AUTO-AIUTO-VST3-mac` artifact from the Actions run. The expected install location is `~/Library/Audio/Plug-Ins/VST3/`.
