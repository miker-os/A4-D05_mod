# Changelog

## v0.1.0-alpha.2

### Added

- Preview a highlighted Sound from a compatible A4-D05 Transfer build through the A4’s MIDI OUT. The A4 displays the Sound name and queues the two temporary-patch messages to the D-05. Silent USB audition remains available.
- Save a Sound with **YES + SOUND** from a partial or FX page in D‑05 Edit. The save view opens at the last Browser source and searches for a free writable slot.
- Hold a parameter page key to see the current encoder values. D‑05 Edit also shows the active Pattern, and the OSC1 structure diagram appears beside its control.

### Changed

- Double-tap **CV** to reopen the Browser at the last viewed Sound. In the +Drive Browser, hold **PAGE** and press steps 1–16 to select banks A–P.
- **LEVEL** adjusts D‑05 patch volume in standard TRK6 and in Edit. The partial AMP page still controls individual partial levels.
- The 64 companion slots use bounded memory and read from +Drive as needed. Save the Project to +Drive before enabling Kit pairing.

### Fixed

- CV/TRK6 sequencer playback could freeze when entering a misaligned firmware hook.
- Panel keys and external MIDI could play the D‑05 without recording CV/TRK6 trigs. Both paths now reach the native live recorder and retain their monitoring output.
- Saving a new Project to another +Drive slot could leave D‑05 Kit pairing pointed at the old slot.

## v0.1.0-alpha

Initial source-only alpha with D‑05 editing, sequencing, Sound storage and paired Kits for the Analog Four MKI.
