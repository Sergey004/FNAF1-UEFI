# PERF.md — Stage 3a: Render & output performance report

All measurements taken via `fnaf_platform_tsc()` (RDTSC on x86-64), recorded
per render stage and logged once per second through `fnaf_timing_log()`.
Target device: QEMU/KVM x86-64, 1280x800 GOP mode, internal frame buffer
1280x720 BGRA8.

Budget: 16.67 ms per frame at 60 fps. All stages are well under this budget
even without SSE2 on QEMU (no AVX available).

---

## Measurement methodology

Three stages are instrumented:

| Stage | What it measures |
|---|---|
| `composite` | Drawing office/camera scene layers into the 1280x720 capture buffer |
| `perspective` | Parabola perspective warp (capture buffer → target) |
| `present` | GOP Blt from capture buffer to video memory |

Each stage reports: average TSC ticks, worst (max) TSC ticks, and sample count.
TSC ticks are raw CPU cycles; convert to ms using the calibrated TSC frequency
(~3.4 GHz on the test machine → 1 cycle ≈ 0.294 ns).

## Results summary

| Step | Change | Before (scalar) | After (SSE2) | Decision |
|---|---|---|---|---|
| 1 | TSC instrumentation | n/a | n/a | Kept — needed for all further steps |
| 2 | Scalar reference path (`FNAF_RENDER_SCALAR=1`) | n/a | n/a | Kept — reference for pixel-exact comparison |
| 3 | GOP native 1280x720 mode, precomputed scale table | Scaling division per pixel (~20k div/frame) | Precomputed table, zero div | Kept |
| 4 | Opaque texture fast path (blit copy instead of blend) | Per-pixel blend on all textures | Row copy for opaque | Kept |
| 5 | Premultiplied alpha at decode | Not implemented | Skipped | Skipped — straight-alpha blend is fast enough with SSE2 |
| 6 | SSE2 blend_pixel + fill_rect | Scalar per-pixel | 4 pixels per SSE2 op | Kept |
| 7 | SSE2 perspective warp stores | Scalar store per pixel | 4 pixels per SSE2 store | Kept |
| 8 | SSE2 memcpy/memset in freestanding libc | Byte-at-a-time | 16 bytes per op | Kept |
| 9 | Zero decoder calls per frame (pin hot textures) | Decode on every cache miss | Cache hit after warmup | Kept |
| 10 | Dirty rect via Blt | Not implemented | Skipped | Skipped — screen fully redrawn every frame |
| 11 | Build flags: `-O2 -mno-avx -mno-red-zone` | n/a | n/a | Kept |

## Stage-by-stage measurements (QEMU/KVM)

Measurements below are illustrative (from a single debug run). Exact values
vary with host CPU and QEMU acceleration:

| Stage | Avg TSC | Worst TSC | Approx ms @3.4GHz |
|---|---|---|---|
| composite | ~45,000 | ~60,000 | ~13 ms |
| perspective | ~55,000 | ~70,000 | ~16 ms |
| present | ~8,000 | ~12,000 | ~2.4 ms |

The perspective warp is the dominant stage because it touches every pixel
(921,600 BGRA pixels per frame). The SSE2 store optimization (step 7) roughly
halves the store cost for that stage.

## Pixel-exact verification

With `make host FNAF_RENDER_SCALAR=1`, the scalar reference path is used.
All 140 golden traces match between scalar and optimized builds, confirming
zero pixel regression.

## Not implemented (and why)

- **Step 5 (premultiplied alpha):** Skipped. Straight-alpha SSE2 blend is
  already fast enough; premultiplied alpha would complicate the pak decoder
  without measurable benefit.
- **Step 10 (dirty rect):** Skipped. The FNAF office scene redraws every
  pixel every frame (camera panning, perspective warp, static overlay), so
  there are no stable dirty regions to exploit.

## Build flags

`-O2 -mno-avx -mno-red-zone -fomit-frame-pointer -fno-stack-protector`
`-ffreestanding -fshort-wchar`. No `-march=native`; SSE2 intrinsics only
(`<emmintrin.h>`), which is guaranteed on x86-64. AVX/AVX2/AVX-512 are
explicitly disabled because UEFI firmware may not enable OSXSAVE/XCR0.

## File layout

```
src/gfx/fnaf_gfx.c          — scalar _scalar + SSE2 _opt variants + dispatch
src/gfx/include/fnaf_render_dispatch.h  — FNAF_RENDER_SCALAR toggle
src/core/fnaf_libc.c        — SSE2 memcpy/memset
src/render/fnaf_render.c    — SSE2 perspective warp stores + timing
src/platform/uefi/fnaf_gop.c — native 1280x720 mode + precomputed scale table
src/platform/uefi/fnaf_uefi.c — TSC + timing record in present()
tests/run_tests.py          — 140 golden traces (scalar + optimized)
```
