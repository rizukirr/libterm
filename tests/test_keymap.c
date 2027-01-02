#include "internal.h"
#include "libterm/libterm.h"
#include <assert.h>
#include <stddef.h>
#include <string.h>

static struct lt_event decode_ok(const char *bytes, size_t len, int mode) {
  struct lt_event ev;
  memset(&ev, 0, sizeof(ev));
  size_t consumed = 0;
  enum lt__key_match m =
      lt__key_decode((const unsigned char *)bytes, len, mode, &ev, &consumed);
  assert(m == LT__KEY_MATCH);
  assert(consumed == len);
  return ev;
}

int main(void) {
  struct lt_event ev;
  size_t consumed = 0;

  /* Empty input is a (degenerate) partial. */
  memset(&ev, 0, sizeof(ev));
  assert(lt__key_decode((const unsigned char *)"", 0, 0, &ev, &consumed) ==
         LT__KEY_PARTIAL);

  /* Garbage is no-match. */
  memset(&ev, 0, sizeof(ev));
  assert(lt__key_decode((const unsigned char *)"\x90", 1, 0, &ev, &consumed) ==
         LT__KEY_NOMATCH);

  (void)decode_ok; /* used by later tasks */

  /* xterm normal cursor + Home/End. */
  assert(decode_ok("\x1b[A", 3, 0).key == LT_KEY_ARROW_UP);
  assert(decode_ok("\x1b[B", 3, 0).key == LT_KEY_ARROW_DOWN);
  assert(decode_ok("\x1b[C", 3, 0).key == LT_KEY_ARROW_RIGHT);
  assert(decode_ok("\x1b[D", 3, 0).key == LT_KEY_ARROW_LEFT);
  assert(decode_ok("\x1b[H", 3, 0).key == LT_KEY_HOME);
  assert(decode_ok("\x1b[F", 3, 0).key == LT_KEY_END);
  assert(decode_ok("\x1b[Z", 3, 0).key == LT_KEY_BACK_TAB);

  /* SS3 application-cursor + F1-F4. */
  assert(decode_ok("\x1bOA", 3, 0).key == LT_KEY_ARROW_UP);
  assert(decode_ok("\x1bOH", 3, 0).key == LT_KEY_HOME);
  assert(decode_ok("\x1bOP", 3, 0).key == LT_KEY_F1);
  assert(decode_ok("\x1bOS", 3, 0).key == LT_KEY_F4);

  /* ESC [ P, Q, S (kitty, no modifier): F1, F2, F4. */
  assert(decode_ok("\x1b[P", 3, 0).key == LT_KEY_F1);
  assert(decode_ok("\x1b[Q", 3, 0).key == LT_KEY_F2);
  assert(decode_ok("\x1b[S", 3, 0).key == LT_KEY_F4);
  /* ESC [ R (not a kitty key form): no match. */
  assert(lt__key_decode((const unsigned char *)"\x1b[R", 3, 0, &ev,
                        &consumed) == LT__KEY_NOMATCH);

  /* Horizontal wheel 66 and 67, 70 with Shift, buttons 8 and 9 (128, 129),
   * pressed and released, and codes past the last button (256, 10000000):
   * consumed without an event. */
  {
    static const char *const seqs[] = {"\x1b[<66;5;5M",  "\x1b[<67;5;5M",
                                       "\x1b[<70;5;5M",  "\x1b[<128;5;5M",
                                       "\x1b[<128;5;5m", "\x1b[<129;5;5M",
                                       "\x1b[<256;5;5M", "\x1b[<10000000;5;5M"};
    for (size_t i = 0; i < sizeof(seqs) / sizeof(seqs[0]); i++) {
      size_t n = strlen(seqs[i]);
      assert(lt__key_decode((const unsigned char *)seqs[i], n, 0, &ev,
                            &consumed) == LT__KEY_DISCARD);
      assert(consumed == n);
    }
  }

  /* F1-F4 with modifiers: CSI 1;<mod> P..S (xterm, Windows Terminal). */
  {
    struct lt_event e = decode_ok("\x1b[1;5P", 6, 0);
    assert(e.key == LT_KEY_F1 && e.mod == LT_MOD_CTRL);
  }

  {
    struct lt_event e = decode_ok("\x1b[1;2Q", 6, 0);
    assert(e.key == LT_KEY_F2 && e.mod == LT_MOD_SHIFT);
  }

  {
    struct lt_event e = decode_ok("\x1b[1;3R", 6, 0);
    assert(e.key == LT_KEY_F3 && e.mod == LT_MOD_ALT);
  }

  {
    struct lt_event e = decode_ok("\x1b[1;8S", 6, 0);
    assert(e.key == LT_KEY_F4 &&
           e.mod == (LT_MOD_SHIFT | LT_MOD_ALT | LT_MOD_CTRL));
  }

  /* rxvt: Shift+arrows (lowercase letters), Ctrl+arrows via SS3 lowercase. */
  {
    struct lt_event e = decode_ok("\x1b[a", 3, 0);
    assert(e.key == LT_KEY_ARROW_UP && e.mod == LT_MOD_SHIFT);
  }
  {
    struct lt_event e = decode_ok("\x1bOa", 3, 0);
    assert(e.key == LT_KEY_ARROW_UP && e.mod == LT_MOD_CTRL);
  }

  /* Linux console F1-F5: ESC [ [ A..E. */
  assert(decode_ok("\x1b[[A", 4, 0).key == LT_KEY_F1);
  assert(decode_ok("\x1b[[E", 4, 0).key == LT_KEY_F5);

  /* A complete-but-unknown final is no-match; a bare prefix is partial. */
  memset(&ev, 0, sizeof(ev));
  assert(lt__key_decode((const unsigned char *)"\x1b[", 2, 0, &ev, &consumed) ==
         LT__KEY_PARTIAL);

  /* Tilde edit/function keys. */
  assert(decode_ok("\x1b[2~", 4, 0).key == LT_KEY_INSERT);
  assert(decode_ok("\x1b[3~", 4, 0).key == LT_KEY_DELETE);
  assert(decode_ok("\x1b[5~", 4, 0).key == LT_KEY_PGUP);
  assert(decode_ok("\x1b[6~", 4, 0).key == LT_KEY_PGDN);
  assert(decode_ok("\x1b[1~", 4, 0).key == LT_KEY_HOME);
  assert(decode_ok("\x1b[7~", 4, 0).key == LT_KEY_HOME); /* rxvt */
  assert(decode_ok("\x1b[4~", 4, 0).key == LT_KEY_END);
  assert(decode_ok("\x1b[8~", 4, 0).key == LT_KEY_END); /* rxvt */
  assert(decode_ok("\x1b[15~", 5, 0).key == LT_KEY_F5);
  assert(decode_ok("\x1b[24~", 5, 0).key == LT_KEY_F12);

  /* Modified arrows: ESC [ 1 ; mods A. mods = 1 + bitmask. */
  {
    struct lt_event e = decode_ok("\x1b[1;2A", 6, 0); /* shift+up */
    assert(e.key == LT_KEY_ARROW_UP && e.mod == LT_MOD_SHIFT);
  }
  {
    struct lt_event e = decode_ok("\x1b[1;5C", 6, 0); /* ctrl+right */
    assert(e.key == LT_KEY_ARROW_RIGHT && e.mod == LT_MOD_CTRL);
  }
  {
    struct lt_event e = decode_ok("\x1b[3;3~", 6, 0); /* alt+delete */
    assert(e.key == LT_KEY_DELETE && e.mod == LT_MOD_ALT);
  }

  /* kitty event type on legacy-form keys: ESC [ 1 ; mods : event A and
   * ESC [ n ; mods : event ~. 1 press, 2 repeat, 3 release. */
  {
    struct lt_event e = decode_ok("\x1b[1;1:3A", 8, 0); /* up release */
    assert(e.key == LT_KEY_ARROW_UP && e.mod == 0);
    assert(e.action == LT_KEY_RELEASE);
  }
  {
    struct lt_event e = decode_ok("\x1b[1;5:2C", 8, 0); /* ctrl+right repeat */
    assert(e.key == LT_KEY_ARROW_RIGHT && e.mod == LT_MOD_CTRL);
    assert(e.action == LT_KEY_REPEAT);
  }
  {
    struct lt_event e = decode_ok("\x1b[1;1:1H", 8, 0); /* home press */
    assert(e.key == LT_KEY_HOME && e.action == LT_KEY_PRESS);
  }
  {
    struct lt_event e = decode_ok("\x1b[6;1:3~", 8, 0); /* pgdn release */
    assert(e.key == LT_KEY_PGDN && e.action == LT_KEY_RELEASE);
  }
  {
    struct lt_event e = decode_ok("\x1b[1;2:3P", 8, 0); /* shift+F1 release */
    assert(e.key == LT_KEY_F1 && e.mod == LT_MOD_SHIFT);
    assert(e.action == LT_KEY_RELEASE);
  }
  assert(decode_ok("\x1b[1;5C", 6, 0).action == LT_KEY_PRESS);
  /* An unknown event type is a press: 12 is not 2, 13 is not 3. */
  assert(decode_ok("\x1b[1;1:12A", 9, 0).action == LT_KEY_PRESS);
  assert(decode_ok("\x1b[97;1:13u", 10, 0).action == LT_KEY_PRESS);

  /* Overflowing numeric run must not crash; key resolves by first field. */
  assert(decode_ok("\x1b[3;9999999999~", 15, 0).key == LT_KEY_DELETE);

  /* SGR mouse: ESC [ < Cb ; Cx ; Cy (M|m). */
  {
    struct lt_event e = decode_ok("\x1b[<0;10;5M", 10, 0);
    assert(e.type == LT_EVENT_MOUSE);
    assert(e.key == LT_KEY_MOUSE_LEFT);
    assert(e.x == 9 && e.y == 4); /* 1-based -> 0-based */
  }
  {
    struct lt_event e = decode_ok("\x1b[<0;1;1m", 9, 0); /* release */
    assert(e.type == LT_EVENT_MOUSE && e.key == LT_KEY_MOUSE_RELEASE);
  }
  {
    struct lt_event e = decode_ok("\x1b[<64;3;3M", 10, 0); /* wheel up */
    assert(e.type == LT_EVENT_MOUSE && e.key == LT_KEY_MOUSE_WHEEL_UP);
  }
  /* Incomplete mouse report is partial. */
  memset(&ev, 0, sizeof(ev));
  assert(lt__key_decode((const unsigned char *)"\x1b[<0;1", 6, 0, &ev,
                        &consumed) == LT__KEY_PARTIAL);

  /* kitty CSI-u: ESC [ <code> [; <mods>[:<event>]] u  (modern mode). */
  {
    struct lt_event e = decode_ok("\x1b[97u", 5, 0); /* 'a' */
    assert(e.type == LT_EVENT_KEY && e.ch == 'a' && e.mod == 0);
    assert(e.action == LT_KEY_PRESS);
  }
  {
    struct lt_event e = decode_ok("\x1b[97;5u", 7, 0); /* ctrl+a */
    assert(e.ch == 'a' && e.mod == LT_MOD_CTRL);
  }
  {
    /* shift+a, no associated text (terminal without the text flag): falls
     * back to the base codepoint. */
    struct lt_event e = decode_ok("\x1b[97;2u", 7, 0);
    assert(e.ch == 'a' && e.mod == LT_MOD_SHIFT);
  }
  {
    /* shift+j with associated text: ch is the layout-translated 'J' (74),
     * not the base codepoint 'j' (106) — parity with Windows/legacy paths. */
    struct lt_event e = decode_ok("\x1b[106;2;74u", 11, 0);
    assert(e.ch == 'J' && e.mod == LT_MOD_SHIFT);
  }
  {
    /* Caps Lock typing: no shift mod, but the text codepoint still carries
     * the translated character. */
    struct lt_event e = decode_ok("\x1b[106;1;74u", 11, 0);
    assert(e.ch == 'J' && e.mod == 0);
  }
  {
    /* Multi-codepoint text: only the first is reported in ch. */
    struct lt_event e = decode_ok("\x1b[97;1;97:98u", 13, 0);
    assert(e.ch == 'a');
  }
  {
    /* Shifted-key sub-param on the code field is still skipped; text wins. */
    struct lt_event e = decode_ok("\x1b[106:74;2;74u", 14, 0);
    assert(e.ch == 'J' && e.mod == LT_MOD_SHIFT);
  }
  {
    struct lt_event e = decode_ok("\x1b[97;1:3u", 9, 0); /* 'a' release */
    assert(e.ch == 'a' && e.action == LT_KEY_RELEASE);
  }
  {
    struct lt_event e = decode_ok("\x1b[97;1:2u", 9, 0); /* 'a' repeat */
    assert(e.action == LT_KEY_REPEAT);
  }
  /* Bare modifier: kitty left-shift functional code 57441. */
  {
    struct lt_event e = decode_ok("\x1b[57441u", 8, 0);
    assert(e.key == LT_KEY_LEFT_SHIFT && e.ch == 0);
  }
  /* Caps Lock: kitty functional code 57358. */
  {
    struct lt_event e = decode_ok("\x1b[57358u", 8, 0);
    assert(e.key == LT_KEY_CAPS_LOCK && e.ch == 0);
  }
  /* Keypad Enter 57414: Enter. */
  assert(decode_ok("\x1b[57414u", 8, 0).key == LT_KEY_ENTER);
  /* Keypad navigation 57417..57426: the named keys, with modifiers. */
  {
    static const uint16_t want[] = {LT_KEY_ARROW_LEFT, LT_KEY_ARROW_RIGHT,
                                    LT_KEY_ARROW_UP,   LT_KEY_ARROW_DOWN,
                                    LT_KEY_PGUP,       LT_KEY_PGDN,
                                    LT_KEY_HOME,       LT_KEY_END,
                                    LT_KEY_INSERT,     LT_KEY_DELETE};
    char s[] = "\x1b[57417;5u";
    for (int i = 0; i < 10; i++) {
      s[5] = (char)('0' + (417 + i) / 10 % 10);
      s[6] = (char)('0' + (417 + i) % 10);
      struct lt_event e = decode_ok(s, sizeof(s) - 1, 0);
      assert(e.key == want[i] && e.ch == 0 && e.mod == LT_MOD_CTRL);
    }
  }
  /* Keypad '+' 57413 with text '+': '+'. */
  assert(decode_ok("\x1b[57413;1;43u", 13, 0).ch == '+');
  /* Ctrl+keypad '+' 57413 without text: '+' with Ctrl. */
  {
    struct lt_event e = decode_ok("\x1b[57413;5u", 10, 0);
    assert(e.ch == '+' && e.key == 0 && e.mod == LT_MOD_CTRL);
  }
  /* First and last keypad character, 57399 and 57416: '0' and ','. */
  assert(decode_ok("\x1b[57399u", 8, 0).ch == '0');
  assert(decode_ok("\x1b[57416u", 8, 0).ch == ',');
  /* AltGr alone 57453 and F13 57376: consumed without an event. */
  assert(lt__key_decode((const unsigned char *)"\x1b[57453u", 8, 0, &ev,
                        &consumed) == LT__KEY_DISCARD);
  assert(consumed == 8);
  assert(lt__key_decode((const unsigned char *)"\x1b[57376;1:3u", 12, 0, &ev,
                        &consumed) == LT__KEY_DISCARD);
  assert(consumed == 12);
  /* Private use text U+F8FF on a normal key: reported as typed. */
  assert(decode_ok("\x1b[107;4;63743u", 14, 0).ch == 0xF8FF);
  /* Under report-all-keys, kitty sends Enter/Tab/Backspace/Esc as codepoints;
   * they must yield the SAME named keys as the control-byte path (consistency).
   */
  assert(decode_ok("\x1b[13u", 5, 0).key == LT_KEY_ENTER);
  assert(decode_ok("\x1b[9u", 4, 0).key == LT_KEY_TAB);
  assert(decode_ok("\x1b[127u", 6, 0).key == LT_KEY_BACKSPACE2);
  assert(decode_ok("\x1b[27u", 5, 0).key == LT_KEY_ESC);
  /* A complete but unrecognized CSI (final byte present) is NOMATCH, not a
   * stall. */
  {
    struct lt_event e;
    memset(&e, 0, sizeof(e));
    size_t c = 0;
    assert(lt__key_decode((const unsigned char *)"\x1b[1X", 4, 0, &e, &c) ==
           LT__KEY_NOMATCH);
  }
  /* Partial CSI-u (no final u yet). */
  memset(&ev, 0, sizeof(ev));
  assert(lt__key_decode((const unsigned char *)"\x1b[97;5", 6, 0, &ev,
                        &consumed) == LT__KEY_PARTIAL);

  /* Standalone control byte, modern model: normalize to ch + mod. */
  {
    struct lt_event e = decode_ok("\x01", 1, 0); /* Ctrl+A */
    assert(e.ch == 'a' && e.mod == LT_MOD_CTRL && e.key == 0);
  }
  {
    struct lt_event e = decode_ok("\x1a", 1, 0); /* Ctrl+Z */
    assert(e.ch == 'z' && e.mod == LT_MOD_CTRL);
  }
  /* Named control keys stay named even in modern mode. */
  assert(decode_ok("\r", 1, 0).key == LT_KEY_ENTER);
  assert(decode_ok("\t", 1, 0).key == LT_KEY_TAB);
  assert(decode_ok("\x7f", 1, 0).key == LT_KEY_BACKSPACE2);

  /* Compat model: control byte reported in key, ch=0. */
  {
    struct lt_event e;
    memset(&e, 0, sizeof(e));
    size_t c = 0;
    assert(lt__key_decode((const unsigned char *)"\x01", 1, LT_INPUT_COMPAT, &e,
                          &c) == LT__KEY_MATCH);
    assert(e.key == 0x01 && e.ch == 0 && e.mod == 0);
  }

  /* Compat mode reproduces termbox2 control-byte semantics across the set.
   * Skip 0x1b (ESC): a lone ESC is a sequence prefix (LT__KEY_PARTIAL), not a
   * standalone control-byte MATCH. */
  for (unsigned char b = 0x01; b <= 0x1f; b++) {
    if (b == 0x1b)
      continue;
    struct lt_event e;
    memset(&e, 0, sizeof(e));
    size_t c = 0;
    char in = (char)b;
    enum lt__key_match m =
        lt__key_decode((const unsigned char *)&in, 1, LT_INPUT_COMPAT, &e, &c);
    assert(m == LT__KEY_MATCH);
    assert(e.key == b && e.ch == 0 && e.mod == 0);
  }
  /* Named-key sequences are mode-independent. */
  assert(decode_ok("\x1b[A", 3, LT_INPUT_COMPAT).key == LT_KEY_ARROW_UP);
  assert(decode_ok("\x1b[3~", 4, LT_INPUT_COMPAT).key == LT_KEY_DELETE);

  /* OSC consume: a stray color-query reply (one that arrived after
   * lt_query_color's deadline) is recognized and discarded — never shredded
   * into key events. */
  {
    struct lt_event ev;
    size_t used = 0;
    static const unsigned char osc_bel[] = "\x1b]11;rgb:1c1c/1c1c/1c1c\x07";
    size_t n = sizeof(osc_bel) - 1;
    assert(lt__key_decode(osc_bel, n, 0, &ev, &used) == LT__KEY_DISCARD);
    assert(used == n);

    static const unsigned char osc_st[] = "\x1b]10;rgb:0000/0000/0000\x1b\\";
    n = sizeof(osc_st) - 1;
    assert(lt__key_decode(osc_st, n, 0, &ev, &used) == LT__KEY_DISCARD);
    assert(used == n);

    /* Incomplete OSC: keep reading. */
    assert(lt__key_decode(osc_bel, 5, 0, &ev, &used) == LT__KEY_PARTIAL);
    assert(lt__key_decode((const unsigned char *)"\x1b]", 2, 0, &ev, &used) ==
           LT__KEY_PARTIAL);
    /* OSC whose payload hits a bare ESC not followed by '\\': malformed. */
    static const unsigned char osc_bad[] = "\x1b]11;x\x1b@";
    assert(lt__key_decode(osc_bad, sizeof(osc_bad) - 1, 0, &ev, &used) ==
           LT__KEY_NOMATCH);
  }

  /* ESC [ I and ESC [ O with LT_INPUT_FOCUS: focus in and out, other fields 0.
   * Without it: consumed without an event. */
  {
    static const char *const seqs[] = {"\x1b[I", "\x1b[O"};
    static const uint8_t types[] = {LT_EVENT_FOCUS_IN, LT_EVENT_FOCUS_OUT};
    for (size_t i = 0; i < 2; i++) {
      const unsigned char *seq = (const unsigned char *)seqs[i];
      struct lt_event e;
      size_t used = 0;
      memset(&e, 0xAA, sizeof(e));
      assert(lt__key_decode(seq, 3, LT_INPUT_FOCUS, &e, &used) ==
             LT__KEY_MATCH);
      assert(used == 3 && e.type == types[i]);
      assert(e.mod == 0 && e.key == 0 && e.ch == 0 && e.action == 0);
      assert(e.w == 0 && e.h == 0 && e.x == 0 && e.y == 0);

      used = 0;
      assert(lt__key_decode(seq, 3, LT_INPUT_ALT, &e, &used) ==
             LT__KEY_DISCARD);
      assert(used == 3);
    }
    /* ESC O I (SS3) is not a focus report: no match. */
    assert(lt__key_decode((const unsigned char *)"\x1bOI", 3, LT_INPUT_FOCUS,
                          &ev, &consumed) == LT__KEY_NOMATCH);
  }

  return 0;
}
