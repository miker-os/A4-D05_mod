# D-05 mod patcher

Build the D-05 mod release for the Elektron Analog Four MKI on OS 1.56 from a local copy of `Analog-Four_Analog-Keys_OS1.56.syx`.

## Requirements

- A POSIX environment with Python 3.10 or later, make, and a native C11 compiler available as `cc`.
- ColdFire GCC 16.2.0 targeting `m68k-elf` with `-mcpu=54418` support, and matching GNU binutils. The verified build used binutils 2.47.20260726.
- The stock OS 1.56 SysEx file. The patcher expects its SHA-256 to be `cda4459d14bfba40635440ad9dfa8fc183e5317e5e3ffa7116704f307fdf7010`.

The default toolchain prefix is `~/.local/m68k-elf/bin/m68k-elf-`. Set `M68K_PREFIX` to an alternate prefix including the trailing hyphen. The patcher calls `gcc`, `ld`, `nm`, and `objcopy` using this prefix. The build runs locally with the bundled repacker sources.

## Build

Place your stock file at `stock/Analog-Four_Analog-Keys_OS1.56.syx`. From this directory, run:

```sh
./d05-patch
```

The verified firmware is written to `out/D05_mod.syx`. Both default paths are relative to the launcher. Git ignores firmware files in both folders.

To use different paths, pass `--stock` and `--out`.

```sh
./d05-patch --stock /path/to/Analog-Four_Analog-Keys_OS1.56.syx --out D05_mod.syx
```

Use an existing output directory on a filesystem that supports hard links. The patcher refuses existing destinations, including links to the stock input. It uses a temporary build directory and writes the requested file only after the repacked image matches the hardware-tested D-05 mod release.

```text
8e6797f24754eedb494d41eb704d45da112d5260f125ff7a87f22f69dd0d08f3
```

## Source layout

- `mod-d05/` contains the D-05 mod sources and linker script. Assembly hooks replay instruction spans from the verified local MAIN OS. The driver also reads the operands needed for relocated calls and native record fields from that image.
- `patches.json` describes patch sites, sizes, replacement operations and SHA-256 checks for each original and replacement range.
- `elektron-firmware-tool/` contains the repacker sources used by Remixer, pinned to revision `a5bce9a6af644386d900924082993a805e812874`. This copy uses the A4 1.56 four-byte ELE2 alignment and copies transport markers from the input. See the bundled [repacker license](elektron-firmware-tool/LICENSE).

## Credits

- [mischa85](https://github.com/mischa85/elektron-firmware-tool) for the SysEx repacker.
- [hugz202](https://github.com/hugz202/AE-analog-four-mods) for the Analog Four mods used in A4 Remixer.

## License

The original D-05 mod and patcher are available under the [MIT License](LICENSE), copyright Mike. The bundled repacker carries [Marcel Bierling’s MIT license and copyright notice](elektron-firmware-tool/LICENSE).

The repository contains source code. Supply your own Elektron OS 1.56 SysEx and generate the patched firmware locally.
