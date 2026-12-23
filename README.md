# A4‑D05 Mod

**v0.1.0-alpha.2** · [Changelog](CHANGELOG.md)

Play, sequence, and edit a Roland D‑05 from the Elektron Analog Four MKI’s CV track. D‑05 Edit draws the pitch, filter, and amp envelopes on the A4 display so you can see how the stages fit together.

[Build the mod](#build) · [User manual](MANUAL.md) · [Companion app](#companion-app)

## See the envelope as you edit

| Filter envelope graph | Turning an encoder |
| --- | --- |
| <img src="images/d05-filter-envelope-graph.png" width="366" alt="A4 display mockup showing a multi-stage filter envelope with marked stages"> | <img src="images/d05-filter-envelope-live-edit.png" width="366" alt="A4 editor capture showing a mini filter envelope and the current value in the edited encoder cell"> |

Use the graph page for the full shape. On the knob page, turning an encoder briefly shows the current value in that cell and a mini envelope in the corner. The A4 sends the parameter change over MIDI as you turn.

*Filter envelope graph mockup and emulator capture of live edit feedback.*

## D‑05 Edit overview

![Full D-05 editor mockup panel showing oscillator, filter, pitch, amp, EQ, chorus, and reverb pages, plus encoder and transport states](images/d05-editor-overview.png)

*Editor mockups shown at enlarged display scale.*

This alpha replaces the normal CV track controls. The patcher builds the hardware-tested firmware from your own copy of Elektron OS 1.56. The [manual](MANUAL.md) covers installation, MIDI setup, editing and saving Sounds and paired Kits.

## Companion app

[A4‑D05 Transfer](https://github.com/miker-os/A4-D05-Transfer) lets you browse Roland D‑05 and D‑50 patches, stage them in Pocket, and export Sounds or projects for the Analog Four MKI. A compatible Transfer build can preview a Sound through A4 MIDI OUT over DIN.

![A4-D05 Transfer terminal showing the Roland patch library, selected Sounds in Pocket, and the Analog Four Sound Pool destination](images/a4-d05-transfer.png)

## Requirements

- A POSIX environment with Python 3.10 or later, make, and a native C11 compiler available as `cc`.
- ColdFire GCC 16.2.0 targeting `m68k-elf` with `-mcpu=54418` support, and matching GNU binutils. The verified build used binutils 2.47.20260726.
- The stock OS 1.56 SysEx file. The patcher expects its SHA-256 to be `cda4459d14bfba40635440ad9dfa8fc183e5317e5e3ffa7116704f307fdf7010`.

The default toolchain prefix is `~/.local/m68k-elf/bin/m68k-elf-`. Set `M68K_PREFIX` to an alternate prefix including the trailing hyphen. The patcher calls `gcc`, `ld`, `nm`, and `objcopy` using this prefix. The build runs locally with the bundled repacker sources.

## Build

Place your stock file at `stock/Analog-Four_Analog-Keys_OS1.56.syx`. From this directory, run:

```sh
./d05-patch --out out/A4-D05-Mod-v0.1.0-alpha.2.syx
```

The verified firmware is written to `out/A4-D05-Mod-v0.1.0-alpha.2.syx`. Run the command from the patcher folder so the relative output path resolves correctly. Git ignores firmware files in both folders.

To use different paths, pass `--stock` and `--out`.

```sh
./d05-patch --stock /path/to/Analog-Four_Analog-Keys_OS1.56.syx --out /path/to/A4-D05-Mod-v0.1.0-alpha.2.syx
```

Use an existing output directory on a filesystem that supports hard links. The patcher refuses existing destinations, including links to the stock input. It uses a temporary build directory and writes the requested file only after the repacked image matches the verified release hash.

**A4‑D05 Mod `v0.1.0-alpha.2` firmware SHA‑256**

```text
58014242d3918ddce5d45e9027f744e0325e80a12cd8ff9a9108091ff34cf955
```

## Source layout

- `mod-d05/` contains the D-05 mod sources and linker script. Assembly hooks replay instruction spans from the verified local MAIN OS. The driver also reads the operands needed for relocated calls and native record fields from that image.
- `patches.json` describes patch sites, sizes, replacement operations and SHA-256 checks for each original and replacement range.
- `elektron-firmware-tool/` contains the bundled repacker, based on upstream revision `a5bce9a6af644386d900924082993a805e812874`. This copy accepts ELE2 input, uses four-byte ELE2 alignment for A4 OS 1.56, and takes transport markers from the input. See the bundled [repacker license](elektron-firmware-tool/LICENSE) and the [upstream provenance](https://github.com/mischa85/elektron-firmware-tool/blob/a5bce9a6af644386d900924082993a805e812874/PROVENANCE.md).

## Credits

- Marcel Bierling (mischa85) for the bundled [SysEx repacker](https://github.com/mischa85/elektron-firmware-tool).

## License

Copyright (c) 2026 Mike. The original A4‑D05 Mod and patcher source code on this branch is licensed under the [GNU General Public License, version 3 only](LICENSE) (`GPL-3.0-only`).

You can use the mod to make, perform, release, and sell your music. You can also modify and redistribute the code under the GPLv3 terms.

### Closed-source licensing

If you want to incorporate Mike’s A4‑D05 Mod or patcher code into a product you distribute under closed-source terms, contact [Mike](https://github.com/miker-os) about a separate paid commercial license. Describe the code you want to use, your product, and how you plan to distribute it. Closed-source distribution under this option requires a separate written agreement.

### Bundled software

Marcel Bierling’s bundled `elektron-firmware-tool` is available under its own [MIT license](elektron-firmware-tool/LICENSE). The commercial licensing option covers the A4‑D05 code Mike owns. The patcher uses a stock Elektron OS file you supply locally. Elektron’s firmware is subject to its own terms.
