# AGENTS.md

Instructions for AI coding agents working in this repository. Humans should read [CONTRIBUTING.md](CONTRIBUTING.md) and [AI_POLICY.md](AI_POLICY.md). Everything in CONTRIBUTING.md applies to agents too, and this file adds the rules agents most often break.

libterm is a C11 terminal UI library. It is small, fast and used inside other programs, so a regression in speed, memory or input handling reaches every application that links it.

## Commands

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release -DLIBTERM_WARNINGS_AS_ERRORS=ON
cmake --build build -j
ctest --test-dir build --output-on-failure

# sanitizers, as CI runs them
cmake -B build-san -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_C_FLAGS="-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -g" \
  -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=address,undefined"
cmake --build build-san -j && ctest --test-dir build-san --output-on-failure

# fuzzers (clang), for any change to input decoding, UTF-8 or colour queries
CC=clang cmake -B build-fuzz -DLIBTERM_BUILD_FUZZERS=ON && cmake --build build-fuzz -j
./build-fuzz/tests/fuzz/fuzz_keymap -max_total_time=60 tests/fuzz/corpus/keymap

# rendering benchmark, needs a terminal of a known size
script -qec "stty rows 24 cols 80; ./build/bench/bench_present all" /dev/null | tail -n 9

# Windows code path from Linux
cmake -B build-mingw -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/mingw-w64.cmake
cmake --build build-mingw -j

clang-format -i <touched .c and .h files>   # exactly version 22
```

## Before you change anything

1. Read the whole function you are changing and every caller of it. Fix the cause in the shared function, not the symptom in one caller.
2. Search `tests/` for assertions on the behavior you are about to change. They are the contract.
3. Reproduce the bug first: a test or a small program that fails on `main`. A fix without a failing case is not a fix.

## Performance

The hot paths are `lt_set_cell`, `lt_set_cell_ex`, `lt_print`, `lt_present` and the scans in `src/intrinsics/`, and on input the decoder in `src/shared/keymap.c`. On those paths:

- The common case must not get slower. For cells that is narrow ASCII text. Keep new work behind a branch the common case does not take, and keep the common path a leaf function where it is one today. Check the disassembly if you add a call.
- No new heap allocation, system call, lock or table search per cell or per event.
- `struct lt_cell` stays a 16-byte POD. Byte equality is the diff, and the SIMD scans depend on it.
- Measure before and after on the same machine and put both numbers in the PR. Use `bench_present` for rendering. For a single function, write a small loop over it, take the best of several runs and report time per call. Say which workloads you measured and which you did not.
- Do not claim a speedup you did not measure.

## Memory

- Allocate at init or resize, never per frame, per cell or per event.
- Every buffer has a fixed capacity or a hard cap. Growth must be bounded, and what happens when the cap is reached must be defined and tested.
- New global state goes in `struct lt__state` (`lt__g`) and is reset in `lt_shutdown`.
- Every allocation has a matching free on every path, including error paths. ASan must stay clean.

## Security

Everything read from the terminal is untrusted. A terminal, an ssh peer or a program writing to the pty can send any bytes.

- Check every index against its length before reading. Never read past `len`.
- Numeric fields saturate instead of overflowing (see `lt__km_accum`).
- Every wait has a timeout. No input may make libterm block forever or loop without consuming bytes.
- Malformed input produces U+FFFD or no event. It never crashes, asserts or corrupts state.
- Text passed to `lt_print` and `lt_printf` never reaches the terminal as control bytes: non-printable codepoints become U+FFFD. Keep it that way.
- Code that runs on another thread, such as a Windows console control handler or a signal handler, touches only what is safe there and is ordered against `lt_shutdown`.
- Run the matching fuzzer after any change to decoding.

## Platform rules

- No platform `#ifdef` in `src/shared/`. Add an `lt__plat_*` function instead.
- Windows changes must cross-build with MinGW. State in the PR that you could not run them on Windows if you could not. CI runs them on a real Windows runner.

## Scope

- One logical change per PR. No drive-by refactors, renames or reformatting of code you did not need to touch.
- No new dependencies.
- Update `CHANGELOG.md` under `[Unreleased]` for user-visible changes, in the existing section if one is already there, and the `ROADMAP.md` row if one describes the behavior.

## Comments and docstrings

Write less than you think you need. A reviewer reads every line, and a long comment hides the one fact that matters.

Public API in `include/libterm/libterm.h` gets one `/* ... */` block directly above each declaration. It says what a caller can observe:

- what the function does, in the first sentence
- each parameter that needs more than its name, including whether it may be NULL and who owns it
- the return value and which `LT_ERR_*` codes it can return
- whether it works before `lt_init`

Leave out how it is implemented. When you change a public comment, the API page in the docs site (`rizukirr/libterm-web`, `docs/api/`) needs the same change. Say so in the PR.

```c
/* Copies the back-buffer cell at (x, y) into *out. Returns LT_ERR_OUT_OF_BOUNDS
 * outside the buffer, LT_ERR when out is NULL, LT_ERR_NOT_INIT before lt_init. */
LT_API int lt_get_cell(int x, int y, struct lt_cell *out);
```

Internal code gets a comment only where the code cannot say it: a constraint that is not visible, a terminal or console quirk, a spec, a reason a simpler version would be wrong. Usually one to four lines.

- Name exact bytes and sources: `ESC [ 1 ; 5 A`, xterm mode 1002, `MAPVK_VK_TO_CHAR`.
- Do not restate the code, explain C, or describe what the next line obviously does.
- Do not write history: no "previously", "now", "fixed", "was lost", issue or PR numbers. Describe the code as it is. History goes in the commit message and the CHANGELOG.
- Do not mention AI tools, sessions or prompts.
- A deliberate limit gets one line naming the limit and what would lift it. Do not add `TODO` comments, open an issue.
- Each test case gets one line saying the input and the expected result.

Too much, from a real PR:

```c
/* Ctrl+digit and Ctrl+Shift+digit, modern model. The console delivers
 * uChar = 0 for most digits and a control byte for a few (Ctrl+2 is NUL,
 * Ctrl+6 is 0x1E), so the digit was lost, for example for bookmarks bound
 * to Ctrl+1..9 in Windows Terminal. Report the key's digit (VK '0'..'9',
 * independent of the layout: German Shift+1 is '!', the key is still '1')
 * with the held modifiers, like POSIX with kitty (CSI 49;5u or ;6u). ... */
```

Enough:

```c
/* Ctrl+digit, modern model: the console sends uChar = 0 or a control byte
 * (Ctrl+6 is 0x1E), so take the digit from the VK. AltGr+digit is printable
 * and never gets here. */
```

Style for every comment, docstring, commit message and markdown file: `/* */` blocks in C, sentence case, straight quotes, no em or en dashes, no semicolons in prose. Write a non-ASCII character as its code point (U+00E4) unless the glyph itself matters. clang-format owns line wrapping in C files. In markdown, one line per paragraph.

## Commits and PRs

- Conventional commits, as in `git log --oneline`.
- Do not add AI attribution trailers such as `Co-Authored-By: <model>`, `Claude-Session:` or `Generated-by:`. The human who opens the PR is the author. AI use is disclosed in the PR description, see [AI_POLICY.md](AI_POLICY.md).
- Every claim in a commit message or PR description must come from something that was run: "fails without the fix", benchmark numbers, "tested on Windows". Say plainly what was not run.

## Done means

- [ ] A test that fails on `main` and passes with the change
- [ ] `ctest` green in Release with warnings as errors
- [ ] ASan and UBSan green, fuzzers run if decoding changed
- [ ] Before and after numbers if a hot path changed
- [ ] MinGW cross-build if Windows code changed
- [ ] clang-format 22 on touched files
- [ ] CHANGELOG entry, ROADMAP row if relevant
