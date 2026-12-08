# UEFI_PORT_STATUS — the status of the port

One section per stage of the specification. Last updated 7 December 2026.

---

## Stage 0. Reconnaissance and build skeleton

### What is done

**Toolchain.** clang 18 with target `x86_64-unknown-windows`, `lld-link` for
PE32+ linking, UEFI headers from the EDK2 tree (`../edk2`). Freestanding
build: `-ffreestanding -fshort-wchar -fno-stack-protector -mno-red-zone`,
no libc and no CRT. The image is built directly into PE32+ and loaded by
the firmware — `GenFw` is not needed because `lld-link` itself produces a
correct PE header (machine `0x8664`, subsystem
`IMAGE_SUBSYSTEM_EFI_APPLICATION`).

EDK2 was chosen over gnu-efi because the EDK2 tree is already on the
machine, its license (BSD-2-Clause-Patent) is suitable, and the protocol set
in `MdePkg` covers everything needed: GOP, `SimpleTextInEx`,
`AbsolutePointer`, `SimplePointer`, `SimpleFileSystem`, `Rng`. At the same
time the code is written without EDK2 CRT dependency: own globals
`g_fnaf_bs`, `g_fnaf_st`, `g_fnaf_image_handle`, own GUIDs, and own mini-libc
(`fnaf_libc.c`: `mem*`, `str*`, `snprintf`, `powf`, `log10f`, `sinf`,
`cosf`).

**EDK2 2.11** changed the API:
`EFI_GRAPHICS_OUTPUT_PROTOCOL_MODE::Info` became a pointer to a single
structure, and the mode list is requested via `QueryMode`; `SetMode` moved
from `Mode` to the protocol itself; `Blt` got ten arguments and the type
`EFI_GRAPHICS_OUTPUT_BLT_PIXEL`; pixel formats reduced to four
(`PixelRedGreenBlueReserved8BitPerColor`,
`PixelBlueGreenRedReserved8BitPerColor`, `PixelBitMask`, `PixelBltOnly`);
`AllocatePages` separates `EFI_ALLOCATE_TYPE` and `EFI_MEMORY_TYPE`;
`EFI_FILE_PROTOCOL::Read`/`Write` no longer take the buffer as a separate
argument; `EFI_KEY_DATA` no longer has `EFI_UNPRESSED`, and letters arrive
as `UnicodeChar`; device path stores length in two bytes. All of this is
accounted for.

**Repository skeleton.** `src/core`, `src/render`, `src/gfx`, `src/audio`,
`src/platform/{uefi,host}`, `tools`, `tests`, `docs`. The platform boundary
is a single header `src/platform/platform.h`; the implementation is chosen
at link time, and there is neither `#ifdef` nor hidden function pointers in
the portable code.

**Allocator.** One layer: `fnaf_alloc`/`fnaf_realloc`/`fnaf_free` on top of
`AllocatePages`, first-fit with adjacent block merging. Block header aligned
to 64 bytes, sizes rounded up, so all blocks remain aligned and adjacent
blocks are contiguous. Allocation failure returns `NULL` — the caller shows
a message on screen instead of crashing.

**Input.** Keyboard via `EFI_SIMPLE_TEXT_INPUT_EX_PROTOCOL`, mouse via
`EFI_ABSOLUTE_POINTER_PROTOCOL` with fallback to `EFI_SIMPLE_POINTER_PROTOCOL`.
Polling is non-blocking, from the main loop.

**Time.** TSC calibrated against `BootServices->Stall` with three
measurements; the largest is taken to reduce relative error. Entropy —
`EFI_RNG_PROTOCOL`; if absent, TSC is mixed with the image address.

**Files.** `EFI_SIMPLE_FILE_SYSTEM_PROTOCOL` is found via
`EFI_LOADED_IMAGE_PROTOCOL->DeviceHandle`, so the data directory is the same
one where the image lies. The image path is extracted via a manual device
path walk (EDK2 2.11 has no `DevicePathToStr` without a library).

**Log.** 2 MB ring buffer in memory, mirrored to COM1, flushed to disk at
safe points. No disk writes in the frame loop.

**Graphics.** Only GOP. All modes enumerated to the log, a suitable mode
chosen, nearest-neighbor scaling with black letterbox bars, output via
`Blt(EfiBltBufferToVideo)`. Bars are filled only on geometry change.

**Mouse control.** Scheme taken from the original PC version: cursor
movement left/right pans the office, doors and lights are buttons at the
screen edges, the camera tablet is raised by the strip at the bottom,
cameras are selected by clicking their labels on the map, MUTE CALL is in
the top-left corner. Keyboard remains a fallback (Q/E — lights, Z/C —
doors, Space — tablet, Esc — pause, Enter and arrows — menu). Hotspot
rectangles and the camera map are described in
`src/render/fnaf_hotspots.c` so that what is drawn and what is clickable
cannot diverge.

---

## Golden generator

`tools/golden_reference.cpp` builds the etalon logic files **as is**
(`Game.cpp`, `GameTimer.cpp`, `NightConfig.cpp`, `AnimatronicAI.cpp`,
`PowerSystem.cpp`, `DoorSystem.cpp`, `CameraSystem.cpp`, `Room.cpp`) with a
thin harness. Etalon files are not modified — the build runs from
`../FNAF1-Recomp-proj`, read-only. The harness prints the same trace as
the port.

Etalon logic compiles with plain `clang++ -std=c++11` without changes: XDK
is needed only for render and sound, not for logic. The only adjustment is
in the harness — point logic headers instead of `fnaf.h`, which pulls
`TextRenderer` with `basetsd.h`.

### Results

- `make uefi` — builds, image 23 KB, PE32+, machine `0x8664`,
  subsystem EFI Application, `.reloc` present.
- `make host` — builds.
- `make test` — **all 140 golden traces match** (7 nights × 20 seeds ×
  32100 ticks).
- `./run_qemu.sh` — the game boots in OVMF, finds mouse and keyboard,
  writes diagnostics to COM1.

### Known issues

- Game time in the port runs on real hours with a tick cap, whereas the
  etalon counts exactly one tick per frame. At the same frame rate behavior
  matches; with large frame rate differences the port will lag. This is
  reflected in `docs/PORT_AUDIT.md`, section 1.1.
- `m_halloween` is always off: UEFI has no portable clock.
- The 6 AM screen and the Game Over screen live in the shell, not in
  `Game` — same as in the etalon.

### Questions for the owner

- Toolchain: EDK2 is used from the existing tree. Is that acceptable?
- Control: the original PC mouse scheme is adopted as the basis. Should the
  "MUTE CALL" button be added to the sound scheme of stage 4?
- Is Scott Vision (`ApplyDeuteranomaly`) needed in the UEFI version?

---

## Stage 1. Game logic in C

### What is done

Logic ported to C17 without behavior changes. Files:

| Etalon file | Port file |
|---|---|
| `Game.cpp` | `src/core/fnaf_game.c` |
| `GameTimer.cpp` | `src/core/fnaf_timer.c` |
| `AnimatronicAI.cpp` | `src/core/fnaf_ai.c` |
| `PowerSystem.cpp` | `src/core/fnaf_power.c` |
| `DoorSystem.cpp` | `src/core/fnaf_doors.c` |
| `CameraSystem.cpp` | `src/core/fnaf_cameras.c` |
| `NightConfig.cpp` | `src/core/fnaf_night_config.c` |
| `Room.cpp` | `src/core/fnaf_rooms.c` |
| `main.cpp` (loop) | `src/core/fnaf_loop.c` |

Types (`Types.h`) ported to `src/core/include/fnaf_types.h` with the same
numeric values.

### Porting features

- **Generator.** In the etalon the state is signed `int`, and multiplication
  overflows, which is undefined behavior in C++. In the port the state is
  `uint32_t`, so arithmetic is defined and gives the same sequence.
- **Second generator.** `Game::m_simpleRNG` (seed 42) is not reset between
  nights — this is preserved, otherwise Freddy on night 4 would get a
  different starting level.
- **Generator consumption order** reproduced exactly, including "empty"
  rolls (Chica on 1A, roll at AI = 20).
- **Block order in `UpdateFreddy`** brought to the etalon: door zone →
  4B decision → delay counter → path step.
- **`RegisterAttack`** moves the animatronic to `ROOM_OFFICE`.
- **Feedback with the platform** is done via callbacks with a `user`
  pointer — `Game` itself knows nothing about sound or render.

### Found and fixed discrepancies

The first trace comparison showed discrepancies in nights 3, 4, and 7.
Causes:

1. `RegisterAttack` did not move the animatronic to the office — fixed.
2. Block order in `UpdateFreddy` due to swapping the delay counter and the
   4B decision left Freddy on 4B — fixed.

After fixes there are no discrepancies.

### Results

`make test` — **all 140 traces match line by line**. The trace includes
state, hour, power, rooms and levels of all four animatronics, doors,
lights, monitor, camera, Foxy stage, feed static, and tick event.

### AI branch coverage

All AI branches are covered by traces because traces run through full
nights and include all nights: Bonnie and Chica movement along all edges
of their graphs, all Foxy stages, both Freddy delays, both his blocks
(stage and right light), door roll, retreat on closed door, Foxy bang,
power outage in all three phases, transition to 6 AM from power outage,
kills by all four animatronics.

### Known issues

- The shell (menu, splash, 6 AM screen, Game Over screen) is not yet
  ported: the port currently has only the game loop and night logic.

---

## Stage 2. Pak

### Owner's decision: no conversion

The TZ originally required pak v3 with linear BGRA8 textures. The owner
decided to read the **original fnaf1.pak directly**, which is more correct
in essence:

- BGRA8 would bloat the pak from 253 MB to **1.19 GB** (4–5×), because
  compression is lost;
- on UEFI there is no GPU and no swizzle textures, so DXT would still have
  to be decoded programmatically at runtime — conversion does not eliminate
  the decoder, it only costs memory;
- a linear copy would not fit in 2 GB on real hardware.

Stage 2 is closed by reading the original format.

### What is done

`src/core/fnaf_pak.c` — C loader:

- BE32 header, versions 1 and 2 (in version 2 sound has an extra word with
  bit depth);
- texture tables (9 words) and sound tables (8 or 9 words), name pool;
- DXT1 and DXT5 decoding to BGRA per the etalon algorithm;
- sound normalization: RIFF header removal, byte order determined by mean
  amplitude, 8-bit sample expansion to 16-bit.

### Verification

The decoder is verified pixel-by-pixel against the etalon decoder
(`tools/check_reference_decode.py`) and against PNG dumps of the original
game (`tools/check_textures.py`):

- 605 textures verified, mean RGB error **0.80**;
- exactly the same error is produced by the etalon decoder, so the
  discrepancy is in the original images, not in decoding;
- pixel content matches the etalon byte-for-byte (difference only in R/B
  storage order: BGRA buffer, as required by the frame).

---

## Stage 3. Render and UEFI platform

### What is done

**Rasterizer** (`src/gfx`): alpha blend in the etalon mode
(SRCALPHA/INVSRCALPHA), nearest scaling, fill, fast path for opaque
textures.

**Texture cache** (`src/render/fnaf_textures.c`): 24 slots, on-demand
decoding. Cache must not be smaller: the office touches about a dozen
textures, and with a small cache the panorama would be re-decoded every
frame.

**Render** (`src/render/fnaf_render.c`) — port of `GameRender.cpp`:

- office: 1600x720 panorama, fan (3 frames, 59.4 fps), doors in 16 frames,
  light panels in four states, flickering lamp (every tenth frame dark),
  Golden Freddy in office;
- perspective: serialized object 1324x754 over a 1280x720 window with origin
  (-22,-22), `fB = 1 - zoom/754`,
  `fC(u) = max(0.02, 1 + (fB-1)*curve*(u-0.5)^2)`, bilinear sampling —
  exactly the etalon shader formula;
- panning: 120 or 300 pixels per second by look direction, clamped to [0,
  320], starting from the left edge;
- cameras: all feeds per the `CamFeedFor` table, Foxy's cove by four
  stages, "CAMERA DISABLED" for kitchen, room label, map, blinking selected
  camera button, feed drift;
- HUD: MUTE CALL (blinks during call), AM, Night, Power left:, %, usage
  bar (5 images by level);
- screens: menu, new game newspaper, night cards, Game Over, dark face.

**Font is not ported.** The font atlas is an original game asset, and UEFI
has no concept of a font, so text is not drawn: everything that was text is
simply absent. The hour digits, power and night number in the etalon are
drawn with font strips, so they are also absent.

**Shell** (`src/core/fnaf_shell.c`, `fnaf_menu.c`) — port of the FNAF1 part
of the main loop: disclaimer with 30-tick lock and auto-transition after
2400, menu, new game newspaper, night 7 setup, night card, end of night,
Game Over. Screens count logic ticks, not frames, so they run at the right
speed at any fps.

### Measurements

| What | Value |
|---|---|
| Frame rate in QEMU (OVMF, 1280x800) | 51–73 fps |
| Image size | 50 KB |
| Textures in pak | 605 |
| Sounds in pak | 52 |
| Time to first frame | ~1 s |

At least 30 fps required — met.

### Known issues

- **Mouse in QEMU does not reach the game.** The firmware reports an
  absolute pointer, but the position stays (0,0): OVMF binds the protocol to
  a PS/2 mouse, and absolute QMP events do not touch it. On real hardware
  with a USB tablet the pointer should work; this can only be checked on
  hardware.
- DXT decoding is on the CPU. On very weak hardware a frame could become
  heavier than on Xbox 360, where the GPU unpacks textures.

---

## Stages 4–5

Not started. Work order: sound (4), then saves and exit (5).
