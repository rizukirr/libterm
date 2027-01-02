/* White-box unit tests for the pure Windows mouse-event mapper
 * (lt__win_mouse_event). Hand-built MOUSE_EVENT_RECORD structs, no console I/O.
 * Parity target: the POSIX SGR-1006 mapping (button in ev->key, 0-based coords,
 * shift/ctrl/alt/motion mods). */
#include "internal.h"
#include "libterm/libterm.h"
#include "platform.h"
#include "platform/windows/win_internal.h"

#include <assert.h>
#include <string.h>

static MOUSE_EVENT_RECORD mk(SHORT x, SHORT y, DWORD buttons, DWORD flags,
                             DWORD ctrl) {
  MOUSE_EVENT_RECORD m;
  memset(&m, 0, sizeof m);
  m.dwMousePosition.X = x;
  m.dwMousePosition.Y = y;
  m.dwButtonState = buttons;
  m.dwEventFlags = flags;
  m.dwControlKeyState = ctrl;
  return m;
}

/* Map one record with no button held before it. */
static int map1(const MOUSE_EVENT_RECORD *m, SHORT left, SHORT top,
                struct lt_event *ev) {
  uint32_t held = 0;
  return lt__win_mouse_event(m, left, top, &held, ev);
}

/* Feed a run of button states and check the reported keys. */
static void expect_keys(const DWORD *states, const uint16_t *want, int n) {
  uint32_t held = 0;
  struct lt_event ev;
  for (int i = 0; i < n; i++) {
    MOUSE_EVENT_RECORD m = mk(1, 1, states[i], 0, 0);
    assert(lt__win_mouse_event(&m, 0, 0, &held, &ev) == 1);
    assert(ev.key == want[i]);
  }
}

int main(void) {
  struct lt_event ev;

  /* Left-button press at (5,3), viewport origin (0,0) -> 0-based (5,3). */
  MOUSE_EVENT_RECORD lpress = mk(5, 3, FROM_LEFT_1ST_BUTTON_PRESSED, 0, 0);
  assert(map1(&lpress, 0, 0, &ev) == 1);
  assert(ev.type == LT_EVENT_MOUSE);
  assert(ev.key == LT_KEY_MOUSE_LEFT);
  assert(ev.action == LT_KEY_PRESS);
  assert(ev.x == 5 && ev.y == 3);

  /* Right and middle buttons. */
  MOUSE_EVENT_RECORD rpress = mk(0, 0, RIGHTMOST_BUTTON_PRESSED, 0, 0);
  assert(map1(&rpress, 0, 0, &ev) == 1);
  assert(ev.key == LT_KEY_MOUSE_RIGHT);

  MOUSE_EVENT_RECORD mpress = mk(0, 0, FROM_LEFT_2ND_BUTTON_PRESSED, 0, 0);
  assert(map1(&mpress, 0, 0, &ev) == 1);
  assert(ev.key == LT_KEY_MOUSE_MIDDLE);

  /* All buttons up (no flags) -> release. */
  MOUSE_EVENT_RECORD rel = mk(0, 0, 0, 0, 0);
  assert(map1(&rel, 0, 0, &ev) == 1);
  assert(ev.key == LT_KEY_MOUSE_RELEASE);

  /* Wheel up (positive delta in the high word) and down (negative). */
  MOUSE_EVENT_RECORD wup = mk(0, 0, (DWORD)(120 << 16), MOUSE_WHEELED, 0);
  assert(map1(&wup, 0, 0, &ev) == 1);
  assert(ev.key == LT_KEY_MOUSE_WHEEL_UP);

  /* Build the negative high word via unsigned widening to avoid shifting a
   * negative signed value (UB / -Wshift-negative-value): (WORD)-120 == 0xFF88.
   */
  MOUSE_EVENT_RECORD wdn =
      mk(0, 0, ((DWORD)(WORD)(SHORT)-120) << 16, MOUSE_WHEELED, 0);
  assert(map1(&wdn, 0, 0, &ev) == 1);
  assert(ev.key == LT_KEY_MOUSE_WHEEL_DOWN);

  /* Drag: MOUSE_MOVED with the left button held -> motion modifier set. */
  MOUSE_EVENT_RECORD drag =
      mk(2, 2, FROM_LEFT_1ST_BUTTON_PRESSED, MOUSE_MOVED, 0);
  assert(map1(&drag, 0, 0, &ev) == 1);
  assert(ev.key == LT_KEY_MOUSE_LEFT);
  assert(ev.mod & LT_MOD_MOTION);

  /* Viewport-relative coords: pos (10,10), viewport origin (3,2) -> (7,8). */
  MOUSE_EVENT_RECORD off = mk(10, 10, FROM_LEFT_1ST_BUTTON_PRESSED, 0, 0);
  assert(map1(&off, 3, 2, &ev) == 1);
  assert(ev.x == 7 && ev.y == 8);

  /* Modifier bits from the control-key state. */
  MOUSE_EVENT_RECORD modp = mk(0, 0, FROM_LEFT_1ST_BUTTON_PRESSED, 0,
                               SHIFT_PRESSED | LEFT_CTRL_PRESSED);
  assert(map1(&modp, 0, 0, &ev) == 1);
  assert(ev.mod & LT_MOD_SHIFT);
  assert(ev.mod & LT_MOD_CTRL);

  /* Horizontal wheel is not modeled -> dropped. */
  MOUSE_EVENT_RECORD hw = mk(0, 0, (DWORD)(120 << 16), MOUSE_HWHEELED, 0);
  assert(map1(&hw, 0, 0, &ev) == 0);

  {
    const DWORD l = FROM_LEFT_1ST_BUTTON_PRESSED, r = RIGHTMOST_BUTTON_PRESSED;
    /* Right down, left down, left up, right up: one click each. */
    const DWORD rl[] = {r, r | l, r, 0};
    const uint16_t rl_want[] = {LT_KEY_MOUSE_RIGHT, LT_KEY_MOUSE_LEFT,
                                LT_KEY_MOUSE_RELEASE, LT_KEY_MOUSE_RELEASE};
    expect_keys(rl, rl_want, 4);
    /* Left down, right down, right up, left up: one click each. */
    const DWORD lr[] = {l, l | r, l, 0};
    const uint16_t lr_want[] = {LT_KEY_MOUSE_LEFT, LT_KEY_MOUSE_RIGHT,
                                LT_KEY_MOUSE_RELEASE, LT_KEY_MOUSE_RELEASE};
    expect_keys(lr, lr_want, 4);
    /* Left down twice without a release in between: two presses. */
    const DWORD ll[] = {l, l};
    const uint16_t ll_want[] = {LT_KEY_MOUSE_LEFT, LT_KEY_MOUSE_LEFT};
    expect_keys(ll, ll_want, 2);
  }

  /* Wheel up with the left button held, then left up: wheel, release. */
  {
    uint32_t held = FROM_LEFT_1ST_BUTTON_PRESSED;
    MOUSE_EVENT_RECORD w =
        mk(0, 0, (DWORD)(120 << 16) | FROM_LEFT_1ST_BUTTON_PRESSED,
           MOUSE_WHEELED, 0);
    assert(lt__win_mouse_event(&w, 0, 0, &held, &ev) == 1);
    assert(ev.key == LT_KEY_MOUSE_WHEEL_UP);
    assert(held == FROM_LEFT_1ST_BUTTON_PRESSED);
    assert(lt__win_mouse_event(&rel, 0, 0, &held, &ev) == 1);
    assert(ev.key == LT_KEY_MOUSE_RELEASE);
  }

  /* Button 4 down and up while left is held, and on its own: dropped. The left
   * release after it still arrives. */
  {
    const DWORD l = FROM_LEFT_1ST_BUTTON_PRESSED;
    const DWORD x = FROM_LEFT_3RD_BUTTON_PRESSED;
    uint32_t held = l;
    MOUSE_EVENT_RECORD down = mk(1, 1, l | x, 0, 0);
    MOUSE_EVENT_RECORD up = mk(1, 1, l, 0, 0);
    assert(lt__win_mouse_event(&down, 0, 0, &held, &ev) == 0);
    assert(lt__win_mouse_event(&up, 0, 0, &held, &ev) == 0);
    assert(lt__win_mouse_event(&rel, 0, 0, &held, &ev) == 1);
    assert(ev.key == LT_KEY_MOUSE_RELEASE);
    MOUSE_EVENT_RECORD alone = mk(1, 1, x, 0, 0);
    assert(map1(&alone, 0, 0, &ev) == 0);
  }

  /* Left and right held when mouse input is turned off, or at shutdown: the
   * held state is cleared. */
  lt__g.mouse_held = 3;
  assert(lt__plat_set_mouse(0) == LT_OK);
  assert(lt__g.mouse_held == 0);
  lt__g.mouse_held = 3;
  lt__g.initialized = true;
  (void)lt_shutdown();
  assert(lt__g.mouse_held == 0);

  return 0;
}
