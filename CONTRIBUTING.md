# Contributing to libterm

This page is short, and every rule on it exists because something broke without it.

Using an AI tool? Read [AI_POLICY.md](AI_POLICY.md). Agents should read [AGENTS.md](AGENTS.md), which also lists the performance, memory and security rules every change must meet.

## Quickstart

```sh
git clone https://github.com/rizukirr/libterm.git
cd libterm
cmake -B build
cmake --build build
ctest --test-dir build          # full suite, a few seconds
./build/examples/kbd            # poke it interactively
```

## Toolchain requirements

| Tool | Version | Why it's strict |
|---|---|---|
| clang-format | exactly 22.x | the repo's `.clang-format` uses `Language: C`, which versions 19 to 21 reject outright. CI pins 22 and the tree is formatted to it. |
| CMake | ≥ 3.32 | `cmake_minimum_required` |
| Compiler | GCC, Clang or MSVC (C11) | CI builds and tests all three |

Run `clang-format -i` (v22) on touched C and H files before pushing. The `clang-format` CI job is a hard gate.

## Workflow

- Branch from `main`, one logical change per PR.
- Use conventional commits: `fix(scope): ...`, `feat: ...`, `test: ...`, `docs: ...`, `ci: ...`. `git log --oneline` shows the house style.
- New behavior needs a test that fails without your change. We practice TDD, and reviewers will ask for the pre-fix failure mode.
- If a change alters user-visible behavior, update the relevant `ROADMAP.md` row and add a `CHANGELOG.md` entry under `[Unreleased]`.

## How the code fits together

```
include/libterm/libterm.h   public API (lt_*, LT_*)
src/shared/                 platform-agnostic core, no platform #ifdef
src/internal.h              the lt__plat_* interface and lt__g global state
src/platform/posix/         /dev/tty, termios, SIGWINCH self-pipe
src/platform/windows/       Win32 console API + VT output
src/intrinsics/             SIMD cell scans, six backends, runtime dispatch
```

Shared code never branches on platform. When it needs something platform-specific, it calls a new `lt__plat_*` function.

`struct lt_cell` is a fixed 16-byte POD. Grapheme clusters are interned in `src/shared/egc.c` and `_reserved` holds the cluster id, so byte-equality is a valid diff and the SIMD scans can compare cells as raw memory. `lt_present` (`src/shared/output.c`) scans dirty rows, coalesces changed runs, and emits one cursor move and SGR per run inside a synchronized-update bracket.

Input goes from the platform layer to the pure decoder in `src/shared/keymap.c`, which has no I/O, so tests feed it bytes without a terminal. `LIBTERM_SIMD=auto` builds every backend the arch supports and `src/intrinsics/dispatch.c` picks one at startup.

| Test kind | Example | What it proves |
|---|---|---|
| Unit (link the lib) | `test_egc.c` | API contracts |
| White-box (#include a TU) | `test_posix_input_parse.c` | internal state machines, byte-exact parsing |
| pty byte-capture | `test_posix_sgr_output.c` | exact emitted escape bytes |
| Emitted-ISA assert | `assert_simd_emitted.sh` | each SIMD backend compiled to its ISA |
| Export surface | `test_exports` | only `lt_*` symbols are public |

`docs/` and `external/` are gitignored on purpose. Don't add them to commits.

## The hard-won rules

Each of these comes from a real incident. Read them before touching the corresponding area.

1. Before changing any public-API behavior, `grep -rn` the `tests/` directory for assertions encoding the current contract. They are the spec. A cursor-semantics change once silently broke the shipped `lt_set_cursor` bounds contract, and a pre-existing test caught it.
2. White-box tests `#include` platform TUs. Tests like `tests/test_posix_input_parse.c` compile `src/platform/posix/plat_input.c` directly into the test. So feature-test macros (`_DEFAULT_SOURCE`, `_GNU_SOURCE`) must be defined before any system header, and code in those TUs can't rely on being compiled in isolation.
3. pty byte-tests drain only after a flush point. Output APIs buffer, and `lt_present()` (plus init and shutdown) flushes. Draining the pty master right after `lt_set_cursor`, for example, reads nothing. pty tests are gated off on Apple, because macOS pty buffers are tiny (see "Known blockers" in ROADMAP), and they return 77 (CTest SKIP) when no pty is available.
4. Tests keep their asserts in every build type. `tests/CMakeLists.txt` compiles test targets with `-UNDEBUG`, because Release's `-DNDEBUG` once turned the whole suite into vacuous no-ops. Never write a test that relies on an `assert(...)` side effect being optional.
5. Verify Windows-touching changes with a MinGW cross-build first. The `windows-mingw-native` CI job then runs the suite on a real Windows runner.

   ```sh
   cmake -B build-mingw -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/mingw-w64.cmake \
       -DLIBTERM_BUILD_TESTS=OFF -DLIBTERM_BUILD_EXAMPLES=OFF -DLIBTERM_BUILD_BENCH=OFF
   cmake --build build-mingw
   ```

6. No platform `#ifdef` in `src/shared/`. Platform differences live behind the `lt__plat_*` interface (see "How the code fits together" above).

## Finding work

- Every `[~]` (partial) or `[ ]` (missing) row in `ROADMAP.md` is a task, with notes explaining where it stands.
- Issues labeled `good first issue` and `help wanted`.

## What CI runs on your PR

| Job | What it gates |
|---|---|
| `clang-format` | formatting, pinned v22 |
| `build-test` matrix (linux gcc/clang × scalar/avx2, avx512 compile-only, dispatch, macOS) | build + full test suite per config |
| `windows-mingw-cross` | the Windows code path compiles from POSIX |
| `windows-mingw-native` | the suite executes on a real Windows runner |
| `install-smoke` | `find_package(Libterm)` consumption (default + shared-only) |
| `asan-ubsan` | memory and UB sanitizers over the suite |
| `cross-simd` (aarch64 neon/sve, riscv64 rvv) | non-x86 backends build + test under QEMU |
| `clang-tidy` | static analysis |

A PR is reviewable when everything is green. Releases also re-run everything in Release mode and ship prebuilt binaries automatically (`.github/workflows/release.yml`).

## Code style

clang-format owns layout. Beyond that, match the file you're in: comment density, naming (`lt_` public, `lt__` internal, `LT_` and `LT__` macros) and error-handling shape (`LT_ERR_*` returns, `lt_last_errno` for syscall causes).
