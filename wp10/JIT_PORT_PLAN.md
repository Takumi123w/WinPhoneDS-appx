# ARM32 JIT for the Windows 10 Mobile port

## Source layout

WP10 builds do **not** use the `melonDS-android-lib` submodule or a patch file. All
Windows-specific changes live in real tracked files under `wp10/core/` (a full copy of
the melonDS core). The submodule and the Android build are untouched.

- `wp10/core/src/ARMJIT_A32/ARMJIT_Compiler.{h,cpp}` — the ARM32 JIT backend.
- `wp10/core/src/ARMJIT_Global.cpp`, `ARMJIT_Memory.cpp` — UWP executable-memory path.
- `wp10/core/src/ARMJIT_Compiler.h`, `src/CMakeLists.txt`, root `CMakeLists.txt` —
  backend selection and build wiring for `_M_ARM`.
- `wp10/bridge/CMakeLists.txt` — `ENABLE_JIT=ON` forced; passes `MELONDS_UWP=1` to
  core and bridge. There is no interpreter-only WP10M build.
- `wp10/uwp-cpp/Package.appxmanifest` — declares `codeGeneration`.
- `wp10/bridge/bridge.cpp` — JIT is always requested at boot; probes executable memory
  and falls back to the interpreter only if the OS refuses it (logs an error).

The WP10 workflows (`build-wp10-cpp.yml` for the C++/WinRT appx, `build-core-arm32.yml`
for the core) build from `wp10/core` directly — no submodule fetch, no patch, and both
enable JIT.

## UWP executable memory

`codeGeneration` permits `CreateFileMappingFromApp(..., PAGE_EXECUTE_READWRITE, ...)` +
`MapViewOfFileFromApp`, which is how code slices are allocated. Fast memory (8 GB
reservations) and the VEH fault handler are disabled; the static 128 MB code array is
removed under `MELONDS_UWP`. If executable memory cannot be obtained, JIT falls back to
the interpreter.

## Backend status

`Compiler` keeps `cpu` in r4 and the helper address in r5 across a block. It emits
directly:

- unconditional ARM data-processing ops (AND/EOR/SUB/RSB/ADD/ADC/SBC/RSC/ORR/MOV/BIC/MVN,
  immediate and shifted-register operand forms, S=0, no PC operands), and NOP — with
  inline cycle accounting and `R[15]` updates;
- everything else via `A32_ExecOne`, which sets prefetch state and calls melonDS's own
  `InterpretARM`/`InterpretTHUMB` handlers.

The first compiled block is logged (`A32 JIT: N blocks, direct ops, helper ops`), then
every 100 blocks. Flag-setting ops, Thumb, memory, branches and CP15 still use the
interpreter path.

## Remaining work (speed, not correctness)

Direct Thumb emission (needs N/Z/C/V handling), memory/branch emission, and a host
register cache so guest registers no longer live in RAM. DSVita's ARM32 emitters in
`DSWP/src/jit/emitter/arm32/` are the design reference; it is a separate Rust emulator
and cannot be linked directly.
