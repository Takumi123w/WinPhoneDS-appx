# ARM32 JIT for the Windows 10 Mobile port — status and plan

## What is available

**DSVita (`DSWP/`)** — a separate NDS emulator written in Rust with a full ARM32/Thumb
recompiler:

- `DSWP/src/jit/`: ~24k lines total; `src/jit/assembler/arm32/` (~4.2k) and
  `src/jit/emitter/arm32/` (~2.8k) contain the ARM32 code generator, backed by the
  VIXL macro-assembler (`DSWP/vixl/`).
- The design is basic-block based with liveness analysis, register allocation, hotness
  counters, HLE/pattern substitutions and a tightly coupled JIT<->interpreter dispatch.
- It is not a standalone library: it operates on DSVita's own CPU/RAM structures and is
  written in Rust, so it cannot simply be linked into the C++ melonDS core.

**melonDS core (`melonDS-android-lib/src/`)** — its JIT is C++ but only implements x64
and AArch64:

- `ARMJIT_Compiler.h:24-29`: selects `__x86_64__` / `__aarch64__`, otherwise `#error`.
- `ARMJIT_A64/ARMJIT_Compiler.h:96-288`: the backend interface (compile functions,
  register cache, cycle helpers, jump/branch helpers, patch helpers) — roughly 100 methods.
- `ARMJIT_A64/ARMJIT_Linkage.S`: `ARM_Dispatch`, `ARM_Ret`, `ARM_RestoreContext`.
- `src/CMakeLists.txt:103-150`: per-architecture source lists; `JIT_ENABLED` is defined at
  line 199.
- `ARMJIT_Global.cpp:45-113` and `ARMJIT_Memory.cpp:750-950`: Windows path uses
  `VirtualAlloc`, `VirtualAlloc2`, `MapViewOfFile3`, `AddVectoredExceptionHandler` and
  `LoadLibrary("KernelBase.dll")` — none available to a UWP AppContainer.

**UWP** permits native JIT only when the manifest declares `codeGeneration`, via
`VirtualAllocFromApp` + `VirtualProtectFromApp(PAGE_EXECUTE_READ)` (W^X) or
`CreateFileMappingFromApp` with executable protection + `MapViewOfFileFromApp`.
`VirtualAllocFromApp` itself refuses executable pages; `VirtualProtectFromApp` refuses
PAGE_EXECUTE_READWRITE and requires `codeGeneration`.

## Stages

### Stage 1 — manifest capability (done)
`wp10/app/Package.appxmanifest` now declares `<Capability Name="codeGeneration" />`.

### Stage 2 — UWP executable memory (done, not compiled until JIT is enabled)
Patch `patches/core-windows-arm32.patch` so that under `MELONDS_UWP`:

1. `ARMJIT_Global.cpp`: stop using the static `CodeMemory` array; allocate slices with
   `CreateFileMappingFromApp(INVALID_HANDLE_VALUE, ..., PAGE_EXECUTE_READWRITE, ...)`
   and `MapViewOfFileFromApp`. Expose a runtime success flag so the bridge can disable JIT
   if the capability is not honoured on the device.
2. `ARMJIT_Memory.cpp`: force `FastMemory = false` (no 8 GB reservations, no VEH),
   replace the `VirtualAlloc2`/`MapViewOfFile3` setup with plain `new[]`, and make the
   fault handler a no-op. Effects: slower memory, but correct.
3. `wp10/bridge/CMakeLists.txt` defines `MELONDS_UWP=1` for both the core and the bridge.
4. Next (small): expose `ARMJIT_Global::IsCodeGenAvailable()` through the bridge and log it.
   This requires JIT to be enabled, so it must wait for Stage 3.

### Stage 3 — ARM32 backend (first increment done; expanding)
`melonDS-android-lib/src/ARMJIT_A32/ARMJIT_Compiler.{h,cpp}` now provides a working
call-threaded backend: native code slices contain one `blx` per guest instruction
into `A32_ExecOne`, which sets up prefetch state and calls the same interpreter
handlers (`InterpretARM`/`InterpretTHUMB`) used by the interpreter. Correctness
first; no speedup yet. `ARMJIT_Compiler.h` selects it for `_M_ARM`/`__arm__`,
`src/CMakeLists.txt` adds it for `ARCHITECTURE STREQUAL ARM`, and root CMakeLists
detects `_M_ARM` for MSVC.

The backend keeps `cpu` and the helper address in r4/r5 across a block (one
prologue/epilogue, no per-instruction pointer reloads). It directly emits the whole
unconditional ARM data-processing family (AND/EOR/SUB/RSB/ADD/ADC/SBC/RSC/ORR/
MOV/BIC/MVN, immediate and shifted-register operand forms, S=0, no PC operands)
plus NOP, with inline cycle accounting and `R[15]` updates. All other instructions
(flag-setting ops, Thumb, memory access, branches, CP15) still go through
`A32_ExecOne`, which reproduces prefetch state and calls melonDS's interpreter
handlers. Every 100 compiled blocks a log line reports direct vs helper counts.

The normal `.appx` workflow still builds with JIT off. `.github/workflows/build-wp10-jit.yml`
builds a separate JIT-enabled appx; Settings has an experimental "Enable JIT" toggle
that calls `mel_set_jit()` and takes effect on the next ROM boot.

Remaining for higher speed (not required for a working JIT): direct Thumb
emission (needs N/Z/C/V updates), memory access and branch emission, and a host
register cache so guest registers no longer live in RAM. DSVita's arm32 emitters
(`DSWP/src/jit/emitter/arm32/`) are the design reference for that work.

- `ARMJIT_Compiler.{h,cpp}`: `Compiler` class with the same public API as A64, using a
  small hand-written A32 instruction encoder (no VIXL dependency on Windows).
- Register cache (guest r0-r15 -> host r4-r11), CPSR/cycles held in host registers,
  prologue/epilogue saving callee-saved regs.
- `ARMJIT_Linkage.cpp`: `ARM_Dispatch`, `ARM_Ret`, `ARM_RestoreContext` in C++/inline
  asm for MSVC ARM32.
- Instruction emitters: start with ARM/Thumb ALU, immediate shifts, simple
  loads/stores and branches; `CanCompile()` rejects everything else so those
  instructions stay interpreted. Grow coverage iteratively, using DSVita's
  `emitter/arm32/*` and `assembler/arm32/*` as **design reference only**
  (different register conventions and CPU state).
- `src/CMakeLists.txt`: add `ARCHITECTURE STREQUAL ARM` branch; propagate JIT_ENABLED.

### Stage 4 — integration and validation
- `wp10/bridge/bridge.cpp`: pass `JITArgs` when the platform reports codegen support,
  otherwise `std::nullopt`.
- Optional in-app JIT toggle; log JIT block counts and fallbacks.
- Build with `ENABLE_JIT=ON`, run a real ROM, verify logs show compiled blocks and no
  crashes; compare speed against interpreter.

## Important caveat
Windows 10 Mobile's AppContainer may refuse executable mappings even with the
capability. Stage 2 must detect that at runtime and fall back to the interpreter so the
currently working port is never broken by a JIT build.
