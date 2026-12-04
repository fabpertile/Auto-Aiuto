# DSP rebuild — Stage A: speech detection baseline

## Purpose

This folder starts a clean DSP implementation without modifying the existing
processor's gain decisions. Stage A is an isolated per-microphone speech
activity detector. It is not yet wired into dominance, gain sharing, fader
movement, or MIDI automation.

## Baseline engine

The first baseline uses **libfvad**, a standalone packaging of the WebRTC
Voice Activity Detector. It analyses 10 ms frames and returns a binary
voice/non-voice result. The upstream engine supports aggressiveness modes
0–3; this implementation starts at mode 1 to avoid beginning with the most
restrictive setting.

The detector accepts host-rate mono float audio, converts each 10 ms analysis
frame to 16 kHz signed 16-bit PCM, and feeds the VAD. The audio passed through
the plug-in is not modified.

## Important limitations

- This is a baseline VAD, not a Dugan algorithm and not a claim of Dugan-level
  performance.
- VAD output is not a perfect semantic guarantee that a frame contains normal
  speech. Breaths, tonal noise, reverberation, distant speech and difficult
  signal-to-noise conditions must be evaluated with Fabio's production
  multitracks.
- The 10 ms frame decision is intentionally kept separate from the future
  dominance memory. A current speaker's breath/pause retention belongs in the
  later dominance state machine, not in this speech classifier.
- The aggressiveness mode is an internal engineering setting, not a new UI
  control.
- No adaptive floating noise-floor gate is added in this first baseline. It
  can be evaluated as a later enhancement if real tests show it is needed.

## Next validation

1. Compile the detector with the VST3 project.
2. Add a diagnostic path to expose per-mic VAD decisions without moving
   faders.
3. Evaluate actual isolated multitrack stems in Nuendo: normal speech,
   quiet speech, breaths, pauses, room tone, HVAC, handling noise, bleed,
   and overlapping speakers.
4. Only after the speech/noise decisions are acceptable, connect the detector
   to dominance and the agreed gain-sharing stage.

## Dependency

libfvad is pinned to commit
`532ab666c20d3cfda38bca63abbb0f152706c369` from dpirch/libfvad. Its
upstream license is BSD-3-Clause; retain the upstream license and notices
when distributing the binary.
