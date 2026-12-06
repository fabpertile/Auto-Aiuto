# AUTO AIUTO — engineering prototype

**Developer:** Fabio Pertile  
**Target host:** Steinberg Nuendo 15  
**Framework:** JUCE 8.0.6 / C++17  
**Format:** macOS universal VST3

## Design intent

AUTO AIUTO analyses eight independent, pre-fader microphone feeds and generates control data for eight corresponding Nuendo track volume automation lanes. It does **not** record audio, mix audio, or process the audible signal. The plug-in leaves the audio buffer untouched; its audio inputs are analysis-only.

The analysis feeds must be independent and pre-fader/pre-automation so generated fader movements cannot alter detector readings.

## Gain-sharing philosophy

AUTO AIUTO manages and shares **attenuation**. It is not an upward-gain or make-up-gain processor.

- A microphone that clearly dominates the shared activity can have its attenuation reduced quickly using Attack.
- Less-dominant microphones are attenuated according to their relative share.
- When activity is broadly distributed across three or more effective microphones, it is treated as shared room tone/noise. In that condition, faders are **not allowed to move upward** (towards 0 dB).
- An active microphone does not become more attenuated simply because its own level dips between words or during a breath. It holds its current fader position until another microphone begins opening and takes over; only then do Hold and Decay govern how it yields.
- Release governs the return to maximum attenuation when the entire microphone array has no meaningful input activity.
- There is no Activity Threshold control or fixed make-up gain offset.

The five timing/range controls are Attack, Hold, Decay, Release, and Max Attenuation. Attack governs permitted upward movement when one or two microphones dominate. Hold and Decay govern how an active microphone yields after another microphone begins opening. Release governs the return to resting attenuation when the whole array is inactive. Max Attenuation sets the lower fader limit.

Each microphone also has an independent Weight control (0–200%, 100% neutral) and Mute control. Weight changes that microphone's contribution to the gain-sharing calculation. Mute excludes it from that calculation; it does not mute the audio signal. Reset All Weights restores all eight weights to 100%.

## Activity detection

- Each microphone's level is smoothed (fast to rise, slow to fall) and compared with a noise floor that the plug-in learns for that channel on its own. A microphone only counts as active while it is clearly above its own background noise, so room tone and hiss never count as someone talking. There is still no threshold control.
- When no microphone is active, the last dominant microphone is held through breaths and short pauses. After about 1.5 seconds with the whole array idle, Release returns the faders to resting attenuation.
- Known limit: a perfectly steady signal with no gaps (a sustained tone or constant hum) is gradually treated as noise after roughly half a minute. Speech is not affected, because word gaps keep resetting the learned floor.
- The meters show the smoothed detector level over a -60 to 0 dBFS range. Under each strip the editor shows the gain the DSP computed and the CC value being sent; amber text marks the dominant cohort.

## Nuendo control path

The VST3 analyses the eight channels and sends eight fader values over localhost UDP to the separate `AUTOAIUTO_MIDI_Bridge` companion process. The bridge uses CoreMIDI to send CC7 on MIDI channels 1–8 to the macOS IAC destination `IAC Bus 1`.

1. Enable **IAC Driver → Device is online** in Audio MIDI Setup.
2. In Nuendo, assign the separate Generic Remote to **IAC Bus 1**.
3. Map the eight CC7 controls (MIDI channels 1–8) to the intended microphone track volume controls.
4. Run **AUTO AIUTO Bridge.app** (menu-bar app, no Dock icon). It starts the bridge automatically. The **AA** in the menu bar is green while the bridge is running and IAC Bus 1 is available, and black (grey on a dark menu bar) otherwise. Click it for status, Start/Stop, Launch at Login and the bridge log. Start the bridge before enabling **TRANSMIT AUTOMATION TO HOST** in the plug-in.
5. Put the intended Nuendo microphone tracks into WRITE to record native volume automation; use READ to play it back.

The bridge listens on localhost UDP port 49321 and sends MIDI to the IAC destination. It does not record or alter audio. This is a development/test integration path; EUCON is not implemented.

## Build

GitHub Actions builds the macOS universal VST3 and companion MIDI bridge using JUCE 8.0.6. Download the `AUTO-AIUTO-VST3-mac` and `AUTO-AIUTO-MIDI-Bridge-mac` artifacts from the same successful Actions run.

The configured macOS deployment target is 10.15, which includes Ventura 13 as a deployment target, but the compiled build still requires testing in the target Nuendo/macOS environment before production use.

## Dominance logic

- **Speech-band detector.** The level detectors listen to a copy of each input (HPF 120 Hz plus a +6 dB 1-5 kHz band). The audio is never altered.
- **Threshold.** A mic whose detector level is below this dBFS value never takes part in dominance. Set it just above the room noise.
- **Leader holds until challenged.** The dominant mic never yields to silence or background noise. It keeps dominance (no timeout) until another mic breaks the Threshold, and then the loudest such mic takes over. While the leader is still talking, a challenger or co-dominant mic must be within 3 dB of the level the leader was talking at.
- **Max three.** Never more than three mics are dominant at once.
- **Voting.** Leader changes use votes leaky-integrated over ~200 ms, so a single-block spike cannot take the lead. The VOTE readout under each strip shows the score (0-100).
- **Single mic below.** While the leader's detector level is under this threshold only the leader is dominant. The bottom of the dial is OFF.
