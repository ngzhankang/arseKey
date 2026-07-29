---
paths:
  - "**/*.c"
  - "**/*.h"
---

# C conventions

House style, derived from `include/tg/` and the existing `libs/`. Match the
surrounding code first; these are the defaults when a file gives no signal.

## Formatting
- 4-space indentation, no tabs.
- Opening brace on its own line for functions; same line for control statements.
- One `#include` per line: system/stdlib headers first, a blank line, then
  project headers via angle brackets (`#include <draw_protocol/protocol.h>` —
  the build passes `-I include` and each lib's include dir).

## Naming
- Types: `PascalCase` with a module prefix — `TgResult`, `DgProtocolHeader`.
- Functions: `snake_case` with a module prefix — `tg_result_ok`,
  `dg_protocol_encode_frame`.
- Enum constants: `SCREAMING_SNAKE_CASE` with prefix — `TG_OK`, `DG_MSG_C_HELLO`.
- Header guards: `#ifndef TG_<NAME>_H` / `#define …` / `#endif`.

## Error handling
- Functions that can fail return `TgResult` (`include/tg/result.h`):
  `TG_OK == 0`, errors are negative (`TG_ERR_INVALID`, `TG_ERR_NOMEM`,
  `TG_ERR_NOT_FOUND`, `TG_ERR_UNSUPPORTED`).
- Check with `tg_result_ok(r)` / `tg_result_err(r)`, not bare comparisons.
- Return results by out-parameter (e.g. `size_t *frame_length`); reserve the
  return value for the status code.

## Types & literals
- Use `size_t` for sizes/lengths and fixed-width types (`uint8_t`, …) for wire
  data; include the right header (`<stddef.h>`, `<stdint.h>`).
- Suffix unsigned literals with `u` (`0u`, `3u`) when assigned to unsigned types.
- Small pure helpers in headers are `static inline`.

## Portability
- Target C that builds cleanly under both Linux and FreeBSD toolchains
  (gcc/clang). No compiler-specific extensions outside `include/tg/compiler.h`.
