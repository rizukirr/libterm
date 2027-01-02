# Changelog

All notable changes to libterm are documented here. The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and the project adheres to [Semantic Versioning](https://semver.org/). Before 1.0, minor versions may contain breaking API changes and patch versions never do.

## [Unreleased]

### Added
- Focus events. With `LT_INPUT_FOCUS` set, `lt_poll_event` and `lt_peek_event` report `LT_EVENT_FOCUS_IN` and `LT_EVENT_FOCUS_OUT` when the terminal window gains or loses focus, on POSIX (xterm mode 1004) and Windows (`FOCUS_EVENT` console records). Without the flag POSIX input consumes `ESC [ I` and `ESC [ O` without an event.

### Changed
- `lt_present` lets the terminal scroll when a block of rows moved up or down, and paints only the rows that became visible. Scrolling a 200x60 screen of text by one line sends 621 bytes instead of 31,445 and takes about 40% less CPU time. It uses the scroll region, line feed and reverse index (`ESC [ t ; b r`, LF, `ESC M`), and applies to full-width rows only.

### Fixed
- POSIX input lost F1, F2 and F4 without a modifier on terminals with the kitty protocol. With the disambiguate flag on, kitty sends them as `ESC[P`, `ESC[Q` and `ESC[S`, because the protocol omits the parameters when they have their default values. The decoder accepted these letters only after a modifier parameter, so the key press arrived as an event with neither `key` nor `ch`. F3 is not affected, kitty sends it as `ESC[13~`.
- POSIX input reported kitty functional keys as private use characters in `ch`. The kitty protocol numbers keys without a Unicode character from 57344 to 63743, and the decoder passed every code it did not know through as text, so keypad Enter typed U+E046, keypad Up typed U+E04B and AltGr pressed alone typed U+E06D. Keypad Enter and keypad navigation now report `LT_KEY_ENTER`, `LT_KEY_ARROW_UP` and so on, keypad digits and operators without associated text (for example with Ctrl held) report their character, and a functional key that has neither a name nor a character yields no event.
- `compat/termbox2.h` did not include `<errno.h>`, which `termbox2.h` does. Programs that compare `tb_last_errno()` with `EINTR`, such as termbox2's own `demo/keyboard.c`, failed to compile.
- POSIX `lt_peek_event` restarted its full timeout after input that yields no event, such as a late color reply or a resize to the same size. A steady stream of such input, for example an ignored key held down, kept the call from returning. The timeout now covers the whole call.
- POSIX input reported the horizontal wheel and the extra mouse buttons as other buttons. Only the low two bits of the SGR button code were read, so wheel left (66) arrived as a right click, wheel right (67) as a release and button 8 (128, often "back") as a left click. These codes have no `LT_KEY_MOUSE_*` and are now consumed without an event.
- POSIX input turned a color reply into key presses when `lt_query_color` or `lt_is_dark_background` timed out while the reply was arriving. The bytes read before the deadline were dropped, so the rest no longer looked like a reply and was typed as text, for example `ffff/ffff`. An Esc pressed just before the deadline was lost the same way. The start of the sequence is now put back, so the rest of the reply is dropped and Esc is delivered.
- Windows input lost Ctrl+Alt+letter and Ctrl plus a keypad operator. The console delivers `uChar = 0` for these keys, so no event was produced. The modern model now reports the letter in lowercase, or the keypad `+`, `-`, `*` and `/`, with the held modifiers, like POSIX with kitty. AltGr plus a letter that has no character on the layout still produces no event. Compat mode and keypad digits are unchanged.
- On Windows, `lt_shutdown` left the console on code page 65001. `lt_init` switches the input and output code page to UTF-8, and code pages belong to the console, so the shell and every program started from it afterwards kept the changed value. Programs that write text in the OEM code page (850 on a German system) then showed wrong characters. Both code pages are now saved by `lt_init` and restored by `lt_shutdown`, and also when `lt_init` fails.
- Windows input reported wrong mouse buttons while two were held. A console record carries the state of all buttons, and the mapper reported the highest-ranked held one instead of the one that changed. Right down, left down, left up, right up arrived as right, left, right, release, which is a right click that never happened, and a right click while the left button was held was reported as two more left presses. The mapper now compares each record with the previous one and reports the button that went down, or a release. Buttons past the third, such as "back", have no `LT_KEY_MOUSE_*` and no longer produce an event when clicked.

## [0.1.5] - 2026-12-26

Bug-fix release for POSIX and Windows input and for MSVC builds. No function was added or removed, and the ABI is unchanged from 0.1.4. `lt_version()` returns `"0.1.5"`.

### Changed
- Input decoding of fixed escape sequences no longer scans a table. SS3 keys (`ESC O P`), rxvt Ctrl and Shift arrows and Linux console F1-F5 decode in 3 ns instead of 70 to 100 ns, a bare Alt+key in 2 ns instead of 140 ns, and `ESC [ A` in 4 ns instead of 6.5 ns. The decoded events are unchanged.

### Fixed
- Windows input lost Ctrl plus a key whose base character is not ASCII. The console delivers `uChar = 0` for German Ctrl+Ä and Ctrl+Ö (`VK_OEM_7`, `VK_OEM_3`), so no event was produced, and 0x1B for German Ctrl+Ü (`VK_OEM_1`), which was reported as Escape. The modern model now reports the key's unshifted base character from the keyboard layout (`MapVirtualKeyW`, Latin-1 capitals lowercased) with the held modifiers, like Ctrl+letter. Compat mode, AltGr chords and keys with an ASCII base character (US Ctrl+[) are unchanged.
- POSIX input turned Esc pressed just before an escape sequence into Alt+Esc and stray characters on terminals without the kitty protocol. When a cursor key, a mouse report or a focus report followed within the escape window, the bytes `ESC ESC [ A` were folded into Alt+Esc, and `[` and `A` arrived as typed text. ESC ESC followed at once by `[` or `O` is now reported as a lone Esc, and the sequence is decoded whole. A plain ESC ESC stays Alt+Esc.
- POSIX input reported the release of a cursor, navigation or function key as a second press on terminals with the kitty protocol. With event types on, these keys keep their legacy form and carry the event as a sub-parameter of the modifiers (`ESC[1;1:3A` is Up released, `ESC[6;1:3~` is Page Down released). The shared decoder stopped at the `:`, and the fallback parser took the final byte as a key press, so every arrow key moved twice. The decoder now reads the event type and sets `action`, and the release is dropped unless `LT_INPUT_RELEASE` is set, as for `CSI u` keys.
- MSVC builds failed. The static library and the DLL import library were both named `term.lib`, so the import library overwrote the static one and the tests did not link. With MSVC the static library is now `term_static.lib`. `bench_present` included `<profileapi.h>` before `<windows.h>`, which fails with "No Target Architecture". CI now builds and tests with MSVC.
- POSIX mouse reporting never reported a drag. `LT_INPUT_MOUSE` enabled xterm mode 1000, which reports press and release only, so `LT_MOD_MOTION` could not occur on POSIX while the Windows backend reports drags through `MOUSE_MOVED`. It now enables mode 1002 (button-event tracking), which adds motion while a button is held. Moves without a button stay silent, and the SGR encoding (1006) is unchanged.

## [0.1.4] - 2026-12-20

Bug-fix release for wide characters and for POSIX and Windows input. No function was added or removed, and the ABI is unchanged from 0.1.3. `lt_version()` returns `"0.1.4"`.

### Changed
- `LT_VERSION_PATCH` in `libterm.h` is 4 and matches `lt_version()` again. It had stayed at 1 since 0.1.1.
- Docs and source comments follow a plainer style: no dashes or semicolons used as punctuation, no bold-label lists, one line per paragraph in markdown. The roadmap marks not-applicable rows `[-]`.
- `lt_wcwidth` answers ASCII, Latin, CJK ideographs and Hangul syllables without the table search, and `lt_print` no longer looks each width up a second time when it stores the cell.

### Fixed
- Wide characters (CJK, emoji) shifted the rest of the row. `lt_print` advanced two cells for a 2-column glyph but left the second cell untouched, and `lt_present` emitted every cell as one character and advanced its cached cursor by one per cell. Whenever that second cell differed from the previous frame, a space went out behind the glyph. Each wide character then took three columns, the row shifted right and the cached cursor ran one column behind the terminal. `lt_set_cell` and `lt_set_cell_ex` now mark the second cell with an internal tail sentinel and clear a stale head or tail when either half is overwritten. The renderer emits nothing for the tail and never starts or ends a diff run between a head and its tail. The sentinel is internal: a caller that passes `0xFFFFFFFF` as a code point gets `U+FFFD`.
- POSIX input folded only the lead byte of Alt plus a non-ASCII character into the Alt event on terminals without the kitty protocol (`ESC C3 A4` is Alt-Ä). The continuation bytes arrived as `U+FFFD` or as stray keys. The whole UTF-8 character is now assembled, from the sequence or with the UTF-8 tail timeout, and reported once with `LT_MOD_ALT`.
- On Windows, Ctrl+C terminated the process (0xC000013A) after a child process sharing the console had re-enabled `ENABLE_PROCESSED_INPUT`. `lt_init` now registers a console control handler, removed by `lt_shutdown`, that clears the flag again and queues the Ctrl+C key the console withheld, so the application still reads it as a key. Ctrl+Break, a `CTRL_C_EVENT` raised while processed input is off, and the close, logoff and shutdown events keep their default handling. Child processes do not inherit the handler, so commands spawned by the application can still be interrupted with Ctrl+C.
- Windows input lost Ctrl+digit and Ctrl+Shift+digit. The console delivers `uChar = 0` for most digits and a control byte for a few (Ctrl+2 is NUL, Ctrl+6 is 0x1E), and only Ctrl+letter was disambiguated. The modern model now reports the key's digit (virtual key `'0'..'9'`, independent of the layout) with the held modifiers, like POSIX with kitty (`CSI 49;5u`). Compat mode, AltGr+digit and numpad digits are unchanged.

## [0.1.3] - 2026-11-09

Bug-fix release for POSIX input. No API or ABI change from 0.1.2. `lt_version()` returns `"0.1.3"`.

### Fixed
- POSIX input dropped F1 to F4 when a modifier was held. xterm, VTE and Windows Terminal send them as `CSI 1;<mod> P..S` (`ESC[1;5P` is Ctrl-F1), and the shared decoder's letter table only knew `A B C D H F`, so the sequence fell through as an empty event. They are decoded on the first pass, with the modifier handled like the cursor keys. Reported in #59.
- POSIX input awaited the continuation bytes of a UTF-8 character only for the 50 ms escape window. Over ssh from a Windows client the bytes of one keystroke can arrive further apart, so the lead byte became `U+FFFD` and the tail a stray key. The tail reader waits up to 500 ms (`LT__UTF8_TAIL_TIMEOUT_MS`). The escape window is unchanged. Reported in #60.

### Changed
- README rewritten in plainer, shorter prose. The `theme` and `resize` examples are listed.

## [0.1.2] - 2026-06-15

Additive API release. The core API and ABI are unchanged from 0.1.1, and every existing `lt_*` symbol behaves identically. `lt_version()` returns `"0.1.2"`. Callers need no code changes.

### Added
- `LT_HEX(rgb)` packs a `0xRRGGBB` hex color into an `lt_attr`, complementing `LT_RGB(r,g,b)`. High bits (attribute flags and the `LT_HI_BLACK` sentinel) are masked, so it is a pure color packer: `LT_HEX(0xRRGGBB) == LT_RGB(0xRR,0xGG,0xBB)`.

## [0.1.1] - 2026-06-13

Tooling and compatibility release. The core library API and ABI are unchanged from 0.1.0, and every `lt_*` symbol behaves identically. `lt_version()` returns `"0.1.1"`. Callers needed no code changes.

### Added
- `compat/termbox2.h`, a single drop-in header mapping the supported termbox2 `tb_`/`TB_` API onto libterm, so existing termbox2 programs compile and link unchanged.
  - Aliased: the functions, the full `TB_KEY_*`, `TB_MOD_*`, `TB_EVENT_*`, `TB_OUTPUT_*` and `TB_INPUT_*` constant sets, colors, attributes, return codes, `struct tb_cell`, `struct tb_event` and `uintattr_t`.
  - Adapted: `tb_get_cell` and `tb_put_cell`.
  - The five functions libterm has no equivalent for (`tb_init_rwfd`, `tb_set_func`, `tb_has_truecolor`, `tb_cell_buffer`, `tb_key_i`) become a compile error naming the `lt_` alternative.
  - `tb_init` keeps libterm's modern key model. Opt into termbox2 control-byte semantics with `tb_set_input_mode(LT_INPUT_COMPAT)`.
- `examples/editor.c`, a minimal text editor (open, edit, save, cursor movement, a Save As prompt, `Ctrl-S` and `Ctrl-Q`) built only against `compat/termbox2.h`.
- libFuzzer harnesses for the three untrusted-input parsers (the escape-sequence decoder, the OSC color-reply parser and the UTF-8 decoder), with seed corpora, a per-PR smoke run and a nightly run of about an hour per target (`-DLIBTERM_BUILD_FUZZERS=ON`, clang only).
- A valgrind memcheck CI job over the pure-unit test subset (new `valgrind_safe` CTest label). It catches uninitialized-memory reads the AddressSanitizer and UBSan job does not, and fails on definite and indirect leaks.

### Documentation
- New wiki page "Porting from termbox2", covering the compat header, what's supported, and the `Ctrl`+letter input-model gotcha with both fixes.
- A fuzzing how-to (`tests/fuzz/README.md`).
- README pointers to the compat header, the porting guide and the editor example.

## [0.1.0] - 2026-06-06

First release. It was re-tagged on 2026-06-06 to fold in the packaging and consumption work that landed right after the original 2026-06-05 tag. It was re-tagged again on 2026-06-07 to fold in the input-correctness fixes below (key-release suppression, Shift+letter text), which the first real consumer found.

### Changed
- Key-release events are no longer delivered by default. On terminals that report them (kitty keyboard protocol on POSIX, the Win32 console), a caller that switched on `key`/`ch` without checking `ev.action` handled every keystroke twice, and typing showed doubled characters. Releases are dropped at delivery. OR the new `LT_INPUT_RELEASE` flag into `lt_set_input_mode` to receive them. Press and repeat events are unaffected.

### Fixed
- Shift+letter on kitty-capable terminals reports the shifted character (`ch='J'`, `LT_MOD_SHIFT`) instead of the base codepoint (`'j'`). The kitty negotiation requests the report-associated-text flag (`CSI > 27 u`), and the CSI-u decoder prefers the layout-translated text codepoint for `ch`, matching the Windows console and legacy POSIX paths. The same mechanism covers Caps Lock typing.
- `lt_arena_restore` freed blocks with raw `free()` instead of the platform allocation macro, mismatching `HeapAlloc` on Windows. The bug was latent, since nothing called it yet.

### Added
- Prebuilt release binaries. Every published GitHub release automatically gets install-tree archives for 6 targets (linux x86_64/aarch64/riscv64, windows x86_64 MinGW, macos arm64/x86_64) plus a `SHA256SUMS` file. They are built in Release mode with runtime-dispatched SIMD and gated by a tag-vs-CMake-version guard (`.github/workflows/release.yml`).
- Consumable as a subproject. `FetchContent` and `add_subdirectory` builds get exactly one target, the static library. `LIBTERM_BUILD_SHARED`, `LIBTERM_BUILD_EXAMPLES`, `LIBTERM_BUILD_BENCH`, `LIBTERM_BUILD_TESTS` and `LIBTERM_INSTALL` default to ON only when libterm is the top-level project, and everything stays opt-in. The CI `fetchcontent-smoke` job (ubuntu, windows, macos) guards this: build and link, no leaked targets, an uninstrumented library (also with `LIBTERM_BUILD_BENCH=ON`), and no install pollution (`tests/smoke_fetchcontent.sh`).
- pkg-config support. Installed trees ship `lib/pkgconfig/libterm.pc`, relocatable (`${pcfiledir}`-relative prefix) so it works wherever a release tarball is extracted. `tests/smoke_install.sh` guards it in CI, including a moved-prefix pass. Artifacts follow Unix naming convention: `libterm.a`, `libterm.so`, `libterm.dll`, link flag `-lterm`. `find_package(Libterm)` version compatibility is `SameMinorVersion` while pre-1.0 and switches to `SameMajorVersion` automatically at 1.0.
- "Without CMake" README section: pkg-config consumption plus the manual `cc`+`ar` scalar build. CI runs the latter verbatim in `tests/smoke_manual_build.sh`, so the documentation cannot rot.
- termbox2 cursor parity. The terminal cursor is hidden by default after `lt_init`. `lt_set_cursor` shows it, and `lt_present` keeps it parked at the set position across frames. `lt_hide_cursor` hides it again.
- Resize correctness end to end. A size change forces the next `lt_present` to repaint every cell, so no stale terminal content survives a shrink. Both platform resize paths share `lt__handle_resize`, and tests validate exactly-once delivery, burst coalescing and no-op suppression.
- Bench instrumentation is isolated. Benches link a dedicated `libterm_bench` copy carrying `LIBTERM_ENABLE_RENDER_STATS`, and the shipped `libterm_static` and `libterm_shared` are always clean.
- termbox2-compatible API (`lt_`/`LT_` prefix) on POSIX and native Win32 Console, with three documented intentional divergences.
- Double-buffered diff renderer with SIMD cell scans (AVX2, AVX-512, NEON, SVE, RVV, scalar fallback) inside synchronized-update brackets.
- Modern input model: kitty keyboard protocol negotiation with legacy fallback, press/repeat/release actions, bare-modifier keys, SGR mouse, and `LT_INPUT_COMPAT` for termbox2 semantics. The decoder consumes stray OSC replies and never shreds them into key events.
- Output modes: normal, 256, 216, grayscale and truecolor. UTF-8, wcwidth and grapheme clusters.
- Color querying with `lt_query_color` (default fg/bg plus palette 0..255, packed `0x00RRGGBB`) and `lt_is_dark_background` (BT.709 light/dark verdict).
  - POSIX does a real OSC 10/11/4 round-trip with timeout, accepts the `rgb:` and URxvt `rgba:` reply forms, and preserves input typed during the query window.
  - Windows reads the native `GetConsoleScreenBufferInfoEx` color table. Palette indexes above 15 return `LT_ERR_UNSUPPORTED_TERM`.
- `examples/theme.c`, a light/dark-themed panel demonstrating the query API and the assume-dark fallback. It quits on `q`.
- Install and export packaging: `install(TARGETS)` plus `LibtermTargets.cmake`, so `find_package(Libterm)` yields working `Libterm::libterm`, `Libterm::static` and `Libterm::shared` targets. `tests/smoke_install.sh` smoke-tests it in default and shared-only configurations.
- Runtime SIMD dispatch. `LIBTERM_SIMD=auto` compiles every backend the target architecture supports and selects at startup from CPU capabilities (x86_64: scalar → AVX2 → AVX-512 via cpuid, aarch64: NEON → SVE via hwcap, riscv64: scalar → RVV via hwcap). One binary is fast on capable CPUs with no illegal-instruction risk on older ones. An explicit `LIBTERM_SIMD=<backend>` still builds a single static backend.
- CI: Linux (4 compiler/SIMD configs), macOS (portable subset plus a pty lifecycle canary, with full pty-test parity tracked in ROADMAP Known blockers), native Windows (`windows-mingw-native`: MinGW build plus ctest), MinGW cross-build, install smoke, sanitizers, and cross-arch emulation (aarch64 NEON/SVE, riscv64 RVV).
