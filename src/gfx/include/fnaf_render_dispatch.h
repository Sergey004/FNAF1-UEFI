/*
 * fnaf_render_dispatch.h - dispatch between scalar reference and optimized
 * render paths.
 *
 * When FNAF_RENDER_SCALAR is 1, the scalar implementation is used (reference
 * for pixel-exact comparison). When 0, optimized paths (SSE2 etc.) are used
 * when available, falling back to scalar otherwise.
 *
 * Stage 3a, step 2: keep the scalar path as a reference for tests.
 */
#ifndef FNAF_RENDER_DISPATCH_H
#define FNAF_RENDER_DISPATCH_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Build flag: 1 = force scalar reference, 0 = use optimized paths. */
#ifndef FNAF_RENDER_SCALAR
#define FNAF_RENDER_SCALAR 0
#endif

/* Dispatch macro: use scalar when FNAF_RENDER_SCALAR is set, otherwise try
 * optimized. Individual functions must provide _scalar and _opt variants. */
#if FNAF_RENDER_SCALAR
#define FNAF_DISPATCH_SCALAR_ONLY
#else
#define FNAF_DISPATCH_HAS_OPT
#endif

#ifdef __cplusplus
}
#endif

#endif /* FNAF_RENDER_DISPATCH_H */
