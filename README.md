# FNAF 1 — UEFI port

A port of Five Nights at Freddy's 1 to a UEFI application for x86-64. The
game boots from a FAT32 stick with no operating system, and runs on the
firmware's own graphics, keyboard, mouse and (optionally) audio.

The game logic is ported from the Xbox recompilation project, which stays
read-only and is used as the behavioural reference. The logic is written in
C17 and lives in `src/core`; the renderer, the mixer and the pak loader are
written in C as well. Nothing is shared between the two repositories.

## Building

```
make uefi     # build/BOOTX64.EFI
make host     # the host build used by the tests
make test     # the golden trace comparison
make qemu     # boot the game in QEMU
```

The UEFI build needs clang with the `x86_64-unknown-windows` target,
`lld-link`, and the headers of the EDK2 tree (the default location is
`../edk2`). The host build needs nothing but clang and Python 3.

## Running

Copy `build/BOOTX64.EFI` to `EFI/BOOT/BOOTX64.EFI` on a FAT32 stick, and put
`fnaf1.pak` next to it. `./run_qemu.sh` does this for you and starts QEMU
with OVMF.

The game needs a pointer for the full control scheme; the keyboard works as
a fallback. See `docs/UEFI_PORT_STATUS.md` for the current state and
`docs/PORT_AUDIT.md` for the audit of the reference.

## Layout

```
src/core/        the game logic, pure C, no platform calls
src/render/      the renderer and the input mapping
src/gfx/         the software rasteriser
src/audio/       the mixer and the decoders
src/platform/    the platform boundary and its two backends
  platform.h       the one header the portable code depends on
  uefi/            the UEFI backend
  host/            the headless backend used by the tests
tools/           the offline tools (the pak converter, the golden harness)
tests/           the test suite
docs/            the documentation
```

## The platform boundary

`src/platform/platform.h` is the only thing the portable code depends on.
The implementation is chosen at link time: `src/platform/uefi` for the EFI
build, `src/platform/host` for the tests. There are no `#ifdef`s and no
function pointers hidden in the portable code.

## Legal

No assets of the original game are in this repository. The pak is supplied
by the owner and is not committed. See `NOTICE` for the licences of the
dependencies.
