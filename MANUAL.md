# A4‑D05 Mod `v0.1.0-alpha.2`

Use the **CV** track of an Elektron Analog Four MKI (A4) to play, sequence and edit a Roland D‑05. The A4 sends MIDI. The Roland makes the sound. This alpha repurposes track 6 (TRK6), so plan on losing the A4’s normal analog CV controls and outputs.

[Install](#install) · [Connect](#connect) · [Quick start](#quick-start) · [D‑05 Edit](#editor) · [Sequence](#sequence) · [Save](#save) · [Recall](#recall)

## Install

You need an **Analog Four MKI**, a computer, a USB data cable, Elektron Transfer and your own stock Elektron OS 1.56 SysEx file. The stock filename also mentions Analog Keys. This release targets the MKI only.

**Back up your Projects and Sounds before installing this unofficial alpha.** Keep the original OS file. Use a spare Project for the first session.

### Build the SysEx

1. Unpack the standalone patcher. Open a terminal in the folder containing `d05-patch`.
2. Check the [build requirements](README.md#requirements). You need a POSIX shell, Python 3.10+, make, a C11 compiler named `cc`, ColdFire GCC 16.2.0 for `m68k-elf` with `-mcpu=54418` support and matching GNU binutils. The default prefix is `~/.local/m68k-elf/bin/m68k-elf-`. If yours differs, set `M68K_PREFIX` including the trailing hyphen.
3. Copy the original file to `stock/Analog-Four_Analog-Keys_OS1.56.syx`. The patcher checks the [stock file hash](README.md#requirements).
4. Run this command. Use a new output filename on a filesystem that supports hard links. The patcher refuses to overwrite files.

```sh
./d05-patch --out out/A4-D05-Mod-v0.1.0-alpha.2.syx
```

The patcher verifies the result before writing it. To check it again on macOS, run `shasum -a 256 out/A4-D05-Mod-v0.1.0-alpha.2.syx`. On Linux, use `sha256sum` with the same path.

**A4‑D05 Mod `v0.1.0-alpha.2` firmware SHA‑256**

```text
58014242d3918ddce5d45e9027f744e0325e80a12cd8ff9a9108091ff34cf955
```

Stop if the hash differs. Check the stock file and toolchain before trying again.

### Update the A4 over USB

1. Connect the powered A4 to the computer. Press **FUNC + GLOBAL** (C2). Under **SYSTEM → USB CONFIG**, choose **USB MIDI**. Use **SYSTEM → OS UPGRADE** for the normal USB update.
2. In Elektron Transfer, select the A4 for both MIDI IN and MIDI OUT on **CONNECTION**. Connect, then drag `out/A4-D05-Mod-v0.1.0-alpha.2.syx` onto **DROP**.
3. Watch the A4 display. Press **YES** when prompted to confirm. Keep power and USB connected until the A4 finishes and restarts.

These steps follow the Analog Four OS 1.56 User Manual, §12.9. The power-on startup menu uses a different, DIN-only update procedure.

## Connect

- Connect **A4 MIDI OUT → D‑05 MIDI IN** with a five-pin DIN MIDI cable. Power the Roland and monitor its audio output through headphones or a mixer. No return cable is needed for this workflow.
- On the A4, open **FUNC + GLOBAL → MIDI CONFIG → PORT CONFIG**. Set **OUT PORT FUNCTIONALITY** to **MIDI** and **OUTPUT TO** to **MIDI** or **MIDI+USB**.
- Under **MIDI CONFIG → CHANNELS**, set **TRACK D05 CHANNEL** to the Roland’s receive channel. Start with **1** on both. Avoid assigning the same channel to another active track. The editor sends Roland SysEx to device ID `00h` even if you change the note channel. See the [Roland D‑05 Parameter Guide](https://static.roland.com/assets/media/pdf/D-05_ParameterGuide_eng02_W.pdf#page=36).
- For an optional keyboard, connect **keyboard MIDI OUT → A4 MIDI IN**. Enable **RECEIVE NOTES**, set **INPUT FROM** to **MIDI** or **MIDI+USB**, and set **AUTO CHANNEL** to the keyboard’s transmit channel. Try it with D‑05 Edit open.

## Quick start

Here **FUNC** means FUNCTION, **YES** means YES/SAVE and **NO** means NO/RELOAD. **KIT** and **SOUND** are the lowest C and D keys (C1 and D1). For a shortcut, hold the first key and tap the second.

1. Close any menus. Tap and release **CV** to select **D05** on TRK6. Play the A4 mini-keyboard. You should hear the Roland’s current patch.
2. Hold **CV** for about half a second. D‑05 Edit opens on **TRK1**, Upper partial 1, **FILT**. Opening Edit uses the A4’s working copy. It does not read the patch from the Roland.
3. To start both units from the same patch, [recall a saved Sound](#recall). If your library is empty and you want to start fresh, press **FUNC + SOUND** inside Edit, choose **CLEAR D05 SOUND** and confirm. This discards the working edits and sends **INIT** to the Roland’s temporary patch. Save anything you want to keep first.
4. In Edit, play a note and turn encoder **A** on **FILT**. Watch the **CUT** readout. Press **NO** to return to the original track. Tap **CV** if needed to reselect D05.

## Editor

Tap a track key to choose what to edit. Holding **CV** again or pressing **NO** leaves Edit. Hold **TRK1–4** to leave Edit on that A4 track.

| Tap in Edit | Selection |
| --- | --- |
| TRK1 / TRK2 | Upper partial 1 / 2 (UP1 / UP2) |
| TRK3 / TRK4 | Lower partial 1 / 2 (LP1 / LP2) |
| FX or CV | Shared patch and tone pages |
| LEFT / RIGHT | Previous / next page |

Encoders **A–E** follow the top row from left to right, **F–J** the bottom. Turn to edit, or press and turn for larger steps where supported. **LEVEL** adjusts patch volume (0–100) in standard TRK6 and throughout Edit. Use LVL on the partial AMP page for individual levels. Hold a page key from PERF through LFO to see the knob values, including on FX. On OSC1 the diagram beside STR shows the structure. The bottom strip follows the active Pattern. Edits go to the Roland as you work.

| On a partial | Page |
| --- | --- |
| FILTERS | FILT |
| OSC1 repeatedly | OSC1 → PENV knobs → PENV graph |
| ENV or AMP repeatedly | ENVF or ENVA, alternating knobs and graph |
| PERF / ARP / NOTE / OSC2 | TONE / MOD / OSC / PUL |
| LFO repeatedly | LFO 1–2 / LFO 3 |

![OSC1 mockup showing two rows of three controls](images/A4-D05-Mod-v0.1.0-alpha-osc1-mockup.png)

*OSC1 layout mockup. A–C line up with TUN, FIN, STR and F–H with WAV, PCM, PW. The sample name is an example.*

Tap **FX**, then **AMP** for EQ, **FILTERS** (CHORUS) for CHR or **ENV** (REVERB) for REV.

![EQ mockup with Upper and Lower rows](images/A4-D05-Mod-v0.1.0-alpha-eq-mockup.png)

*EQ layout mockup. A–E edit Upper and F–J edit Lower. Both rows show LOF, LOG, HIF, HIG and HIQ. The Kit name, tempo and pattern vary.*

**Mute and group.** In Edit, **FUNC + TRK1–4** toggles the corresponding partial’s mute. Hold **BANK GROUP** and tap each desired partial to group edits. A data encoder applies the focused value to the group. Blinking track LEDs mark members. Membership persists when you leave Edit, so toggle members off individually to resume single-partial edits.

## Sequence

1. Leave Edit and tap **CV**. Choose an empty pattern. On **NOTE**, set pitch, velocity and length. TRK6 sends sequenced notes automatically on **TRACK D05 CHANNEL**.
2. Press **RECORD** for grid recording. Tap trigs **1, 5, 9, 13**. Press **PLAY** to hear the pattern and **STOP** to finish.
3. To try the arpeggiator, open **ARP** and enable it for TRK6. Hold several mini-keyboard notes or play the pattern. The Roland receives the generated notes. Release the last key to end a live arpeggio after the current gate.

**UP/DOWN** changes keyboard octave. To transpose the TRK6 pattern by a semitone, press **CV + UP/DOWN** before the long press takes effect. Both gestures work in Edit too. D‑05 editor parameter locks are unavailable in this alpha.

For live recording, select CV, hold **RECORD** and press **PLAY**, then play the A4 keys or an external MIDI keyboard. Press **STOP** to finish and **PLAY** to hear the recorded trigs.

## Save

The **working Sound** is the patch currently in the A4 editor. A library Sound and a paired Kit each store their own copy. Updating one leaves the other unchanged.

| Goal | Use | Where it lives |
| --- | --- | --- |
| Reuse the Sound in this Project | YES + SOUND → SOUND POOL | One of 128 Project slots. Save the Project to persist it on +Drive. |
| Reuse the Sound across Projects | YES + SOUND → +DRIVE | Shared library, banks A–P, 256 slots each |
| Bring back the patch with an A4 Kit | D05 KIT ON, then SAVE KIT | A separate copy for that Project’s Kit number, 1–64 |

### Save Sound

1. Hold **YES** and tap **SOUND** in Edit or in standard CV track view.
2. In standard view, choose **SOUND POOL** or **+DRIVE** with **UP/DOWN** and press **YES**. Edit opens the last Browser source directly. It starts at the first free writable slot, searching from the viewed bank on +Drive. A full library keeps the previous selection. **NO** from the list returns to Edit.
3. Select a slot with **UP/DOWN**. On +Drive use **LEFT/RIGHT** to change banks. Press **YES**. If **REPLACE SOUND?** appears, check the destination before confirming. **NO** backs up.
4. Move the name cursor with **LEFT/RIGHT** and change characters with **UP/DOWN**. Enter up to 15 characters. Press **YES** to write.
5. For a Pool Sound, use **FUNC + GLOBAL → PROJECT → SAVE PROJECT** to save the Project to +Drive.

### Pair a Kit

**Enable pairing before editing or recalling the Sound you want to save.** Turning pairing on can load the previous copy or INIT. If you already have edits, save a library Sound first.

1. Save a new Project to a +Drive slot. Select an A4 Kit numbered **1–64**.
2. Press **FUNC + KIT**. If the row reads **D05 KIT OFF**, highlight it and press **YES**. Reopen the menu to check **D05 KIT ON**. If already ON, leave it alone. Kits 65–128 have no pairing row.
3. Edit or recall the Sound you want. Return to standard view. Use **YES + KIT** or **FUNC + KIT → SAVE KIT** and confirm the intended slot. With pairing on, saving to another slot in 1–64 also enables pairing there.
4. Save the Project to keep the A4 Kit and pattern changes. For a test, load another Kit and then load the paired Kit again.

Switching pairing **OFF** keeps the saved D‑05 copy and skips automatic recall. Saving the A4 Kit while OFF leaves that copy intact. A stock `.afprj` export omits the paired D‑05 data. Keep separate library copies of important Sounds.

### Preview from A4-D05 Transfer

In a compatible Transfer build, choose the A4 MIDI OUT preview route and press **P** on a Sound. Connect the computer to the A4 by USB and route A4 MIDI OUT to D‑05 MIDI IN. The A4 shows the Sound name and sends the temporary patch. The app can confirm that the A4 queued the transfer. Listen to the D‑05 to confirm it received the patch. Preview does not save to a Kit, the Sound Pool, or +Drive. Silent A4 audition remains available.

## Recall

1. In standard track view, select **CV** and press **FUNC + SOUND**. Inside Edit that shortcut opens the Sound menu instead. Double-tap **CV** to reopen the last viewed source and Sound from either view. This selection lasts for the current session. Hold **PAGE** on +Drive and press a lit step (1–16 for A–P) to jump to the first visible D‑05 Sound in that bank. Release **PAGE** to leave bank selection.
2. Press **LEFT** for the source menu. Choose **SOUND POOL** or **+DRIVE** and press **YES**.
3. Highlight a D‑05 Sound and press **YES**. The Browser closes and the A4 sends the working copy to the Roland. **NO** cancels. Loading from +Drive consumes no Pool slot. Save the paired Kit separately if you want it to recall this version.

| Action | What reaches the Roland |
| --- | --- |
| Confirm a Sound in the Browser | Full temporary patch in two Roland DT1 SysEx messages |
| Load or reload an enabled Kit with a saved D‑05 copy | Full temporary patch |
| Turn an editor encoder | The changed parameter data |
| Confirm CLEAR D05 SOUND | Full INIT patch |
| Save a Sound, restore at power-up or open Edit | No automatic patch transmission |

Pressing **YES** alone on an editor page does not send the patch. Allow a Browser or Kit transfer to finish before editing. A power cycle can restore the A4’s working Sound silently. To resynchronize, recall the Sound or reload its enabled Kit. These transfers update the Roland’s temporary patch. Use the Roland’s own write procedure to keep a patch in its internal memory.

### If something seems wrong

- **Notes work but edits do not.** Check the DIN OUT connection and Roland SysEx reception. Recall a known Sound to synchronize the two units.
- **No notes.** Check the Roland’s audio output, the A4 output port and TRACK D05 CHANNEL. Check that TRK6 is unmuted.
- **D05 KIT LOADING.** Wait for the Project to finish loading and try again. If a save reports failure, keep the working Sound open and check the destination before changing Kits.
