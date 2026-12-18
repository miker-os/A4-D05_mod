# A4‑D05 Mod `v0.1.0-alpha`

Use an Elektron Analog Four MKI to play, sequence and edit a Roland D‑05 on CV/TRK6. This standalone patcher builds the hardware-tested firmware from your own copy of Elektron OS 1.56.

Start with the [user manual](MANUAL.md) for installation, MIDI setup, editing and saving Sounds and paired Kits. This alpha replaces the normal CV track controls.

## Requirements

- A POSIX environment with Python 3.10 or later, make, and a native C11 compiler available as `cc`.
- ColdFire GCC 16.2.0 targeting `m68k-elf` with `-mcpu=54418` support, and matching GNU binutils. The verified build used binutils 2.47.20260726.
- The stock OS 1.56 SysEx file. The patcher expects its SHA-256 to be `cda4459d14bfba40635440ad9dfa8fc183e5317e5e3ffa7116704f307fdf7010`.

The default toolchain prefix is `~/.local/m68k-elf/bin/m68k-elf-`. Set `M68K_PREFIX` to an alternate prefix including the trailing hyphen. The patcher calls `gcc`, `ld`, `nm`, and `objcopy` using this prefix. The build runs locally with the bundled repacker sources.

## Build

Place your stock file at `stock/Analog-Four_Analog-Keys_OS1.56.syx`. From this directory, run:

```sh
./d05-patch --out out/A4-D05-Mod-v0.1.0-alpha.syx
```

The verified firmware is written to `out/A4-D05-Mod-v0.1.0-alpha.syx`. Run the command from the patcher folder so the relative output path resolves correctly. Git ignores firmware files in both folders.

To use different paths, pass `--stock` and `--out`.

```sh
./d05-patch --stock /path/to/Analog-Four_Analog-Keys_OS1.56.syx --out /path/to/A4-D05-Mod-v0.1.0-alpha.syx
```

Use an existing output directory on a filesystem that supports hard links. The patcher refuses existing destinations, including links to the stock input. It uses a temporary build directory and writes the requested file only after the repacked image matches the verified release hash.

**A4‑D05 Mod `v0.1.0-alpha` firmware SHA‑256**

```text
8e6797f24754eedb494d41eb704d45da112d5260f125ff7a87f22f69dd0d08f3
```

## Source layout

- `mod-d05/` contains the D-05 mod sources and linker script. Assembly hooks replay instruction spans from the verified local MAIN OS. The driver also reads the operands needed for relocated calls and native record fields from that image.
- `patches.json` describes patch sites, sizes, replacement operations and SHA-256 checks for each original and replacement range.
- `elektron-firmware-tool/` contains the bundled repacker, based on upstream revision `a5bce9a6af644386d900924082993a805e812874`. This copy accepts ELE2 input, uses four-byte ELE2 alignment for A4 OS 1.56, and takes transport markers from the input. See the bundled [repacker license](elektron-firmware-tool/LICENSE) and the [upstream provenance](https://github.com/mischa85/elektron-firmware-tool/blob/a5bce9a6af644386d900924082993a805e812874/PROVENANCE.md).

## Credits

- Marcel Bierling (mischa85) for the bundled [SysEx repacker](https://github.com/mischa85/elektron-firmware-tool).
- Artificial Energy (hugz202) for [AE Analog Four Mods](https://github.com/hugz202/AE-analog-four-mods), used in the separate A4 Remixer project.

## License

The original A4‑D05 Mod sources and patcher are available under the [MIT License](LICENSE), copyright Mike. The bundled repacker carries [Marcel Bierling’s MIT license and copyright notice](elektron-firmware-tool/LICENSE).

The repository contains source code. Supply your own Elektron OS 1.56 SysEx and generate the patched firmware locally.
