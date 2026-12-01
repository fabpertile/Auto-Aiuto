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


## MIDI bridge (current development build)

The VST3 analysis plug-in sends its eight calculated fader values over localhost UDP to the separate `AUTOAIUTO_MIDI_Bridge` companion process. The bridge uses CoreMIDI to send CC7 on MIDI channels 1–8 to the macOS IAC destination named `IAC Bus 1`.

- Enable **IAC Driver → Device is online** in Audio MIDI Setup.
- In Nuendo, use the separate Generic Remote assigned to **IAC Bus 1**.
- Its eight fader controls should be CC7 on MIDI channels 1–8, assigned to the intended eight microphone track volume controls.
- Start the MIDI bridge before enabling **SEND AUTOMATION MIDI** in the plug-in.
- The bridge listens only on localhost UDP port 49321 and sends MIDI only to IAC Bus 1.
- This is a development/test path. It has not yet been verified in a live Nuendo session, and it does not itself guarantee native automation recording; Nuendo must still be in WRITE for the target tracks.

The companion bridge is built as a separate executable artifact by GitHub Actions. It is not an audio processor and does not record, pass through, or alter audio.
