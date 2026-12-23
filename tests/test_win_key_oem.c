/* White-box test for Ctrl + a key with a non-ASCII base character:
 * plat_keys.c is compiled in with MapVirtualKeyW stubbed to a German layout,
 * so the result does not depend on the active keyboard layout. */
#include "libterm/libterm.h"
#include "platform/windows/win_internal.h"

#include <assert.h>
#include <string.h>

/* German layout. Anything not listed is unmapped. */
static UINT test_map_virtual_key(UINT vk, UINT type) {
  if (type != MAPVK_VK_TO_CHAR)
    return 0;
  switch (vk) {
  case VK_OEM_7:
    return 0xC4; /* Ä */
  case VK_OEM_3:
    return 0xD6; /* Ö */
  case VK_OEM_1:
    return 0xDC; /* Ü */
  case VK_OEM_PLUS:
    return '+';
  case VK_OEM_4:
    return 0xDF; /* ß */
  default:
    return 0;
  }
}
#define MapVirtualKeyW test_map_virtual_key
#include "platform/windows/plat_keys.c"
#undef MapVirtualKeyW

static KEY_EVENT_RECORD mk(WORD vk, WCHAR ch, DWORD ctrl) {
  KEY_EVENT_RECORD k;
  memset(&k, 0, sizeof k);
  k.bKeyDown = TRUE;
  k.wRepeatCount = 1;
  k.wVirtualKeyCode = vk;
  k.uChar.UnicodeChar = ch;
  k.dwControlKeyState = ctrl;
  return k;
}

int main(void) {
  struct lt_event ev;

  /* Ctrl+Ä: the console delivers uChar 0. Expect ch 'ä' + CTRL. */
  KEY_EVENT_RECORD ae = mk(VK_OEM_7, 0, LEFT_CTRL_PRESSED);
  assert(lt__win_key_event(&ae, 0, 0, &ev) == 1);
  assert(ev.type == LT_EVENT_KEY);
  assert(ev.ch == 0xE4);
  assert(ev.key == 0);
  assert(ev.mod == LT_MOD_CTRL);

  /* Ctrl+Shift+Ö: the lowercase base character, SHIFT stays in mod. */
  KEY_EVENT_RECORD oe = mk(VK_OEM_3, 0, LEFT_CTRL_PRESSED | SHIFT_PRESSED);
  assert(lt__win_key_event(&oe, 0, 0, &ev) == 1);
  assert(ev.ch == 0xF6);
  assert(ev.mod == (LT_MOD_CTRL | LT_MOD_SHIFT));

  /* Ctrl+Ü: the layout maps it to 0x1B. Must not become Escape. */
  KEY_EVENT_RECORD ue = mk(VK_OEM_1, 0x1B, LEFT_CTRL_PRESSED);
  assert(lt__win_key_event(&ue, 0x1B, 0, &ev) == 1);
  assert(ev.ch == 0xFC);
  assert(ev.key == 0);
  assert(ev.mod == LT_MOD_CTRL);

  /* Ctrl+ß: a lowercase Latin-1 base character is reported unchanged. */
  KEY_EVENT_RECORD sz = mk(VK_OEM_4, 0, LEFT_CTRL_PRESSED);
  assert(lt__win_key_event(&sz, 0, 0, &ev) == 1);
  assert(ev.ch == 0xDF);
  assert(ev.mod == LT_MOD_CTRL);

  /* Ctrl+'+' has an ASCII base character and uChar 0. Still no event. */
  KEY_EVENT_RECORD plus = mk(VK_OEM_PLUS, 0, LEFT_CTRL_PRESSED);
  assert(lt__win_key_event(&plus, 0, 0, &ev) == 0);

  /* US Ctrl+[ keeps its control byte. Modelled by an unmapped VK. */
  KEY_EVENT_RECORD br = mk(VK_OEM_6, 0x1B, LEFT_CTRL_PRESSED);
  assert(lt__win_key_event(&br, 0x1B, 0, &ev) == 1);
  assert(ev.key == 0x1B);
  assert(ev.ch == 0);
  assert(ev.mod == 0);

  /* AltGr (Ctrl+Alt) is not a Ctrl chord. Still no event. */
  KEY_EVENT_RECORD altgr =
      mk(VK_OEM_7, 0, LEFT_CTRL_PRESSED | RIGHT_ALT_PRESSED);
  assert(lt__win_key_event(&altgr, 0, 0, &ev) == 0);

  /* Compat mode: Ctrl+Ü stays the ESC byte. */
  assert(lt__win_key_event(&ue, 0x1B, LT_INPUT_COMPAT, &ev) == 1);
  assert(ev.key == 0x1B);
  assert(ev.ch == 0);

  /* Ctrl+letter and Ctrl+digit are handled before the rule. */
  KEY_EVENT_RECORD ci = mk('I', 0x09, LEFT_CTRL_PRESSED);
  assert(lt__win_key_event(&ci, 0x09, 0, &ev) == 1);
  assert(ev.ch == 'i');
  assert(ev.mod == LT_MOD_CTRL);
  KEY_EVENT_RECORD c1 = mk('1', 0, LEFT_CTRL_PRESSED);
  assert(lt__win_key_event(&c1, 0, 0, &ev) == 1);
  assert(ev.ch == '1');
  assert(ev.mod == LT_MOD_CTRL);

  return 0;
}
