/* White-box test for Windows focus records: plat_input.c is compiled in with
 * the console calls stubbed, so no console is needed. */
#include "libterm/libterm.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <assert.h>
#include <stdint.h>
#include <string.h>

static INPUT_RECORD queue[4];
static int queue_len = 0, queue_pos = 0;

static HANDLE WINAPI stub_get_std_handle(DWORD which) {
  (void)which;
  return (HANDLE)(uintptr_t)0x10;
}
static DWORD WINAPI stub_wait(HANDLE h, DWORD ms) {
  (void)h;
  (void)ms;
  return queue_pos < queue_len ? WAIT_OBJECT_0 : WAIT_TIMEOUT;
}
static BOOL WINAPI stub_read_console_input(HANDLE h, INPUT_RECORD *rec, DWORD n,
                                           LPDWORD nread) {
  (void)h;
  assert(n == 1 && queue_pos < queue_len);
  *rec = queue[queue_pos++];
  *nread = 1;
  return TRUE;
}

#define GetStdHandle stub_get_std_handle
#define WaitForSingleObject stub_wait
#define ReadConsoleInputW stub_read_console_input
#include "platform/windows/plat_input.c"

struct lt__state lt__g;

int lt__plat_get_size(int *w, int *h) {
  *w = 80;
  *h = 24;
  return LT_OK;
}
int lt__handle_resize(int new_w, int new_h, struct lt_event *ev) {
  (void)new_w;
  (void)new_h;
  (void)ev;
  return LT_ERR_NO_EVENT;
}
int lt__win_key_event(const KEY_EVENT_RECORD *k, lt_uchar cp, int input_mode,
                      struct lt_event *ev) {
  (void)k;
  (void)input_mode;
  memset(ev, 0, sizeof(*ev));
  ev->type = LT_EVENT_KEY;
  ev->ch = cp;
  return 1;
}
int lt__win_mouse_event(const MOUSE_EVENT_RECORD *m, SHORT viewport_left,
                        SHORT viewport_top, uint32_t *held,
                        struct lt_event *ev) {
  (void)m;
  (void)viewport_left;
  (void)viewport_top;
  (void)held;
  (void)ev;
  return 0;
}

static void push_focus(BOOL set) {
  INPUT_RECORD *r = &queue[queue_len++];
  memset(r, 0, sizeof(*r));
  r->EventType = FOCUS_EVENT;
  r->Event.FocusEvent.bSetFocus = set;
}

static void push_key(WCHAR c) {
  INPUT_RECORD *r = &queue[queue_len++];
  memset(r, 0, sizeof(*r));
  r->EventType = KEY_EVENT;
  r->Event.KeyEvent.bKeyDown = TRUE;
  r->Event.KeyEvent.uChar.UnicodeChar = c;
}

static void expect_focus(uint8_t type) {
  struct lt_event ev;
  memset(&ev, 0xAA, sizeof(ev));
  assert(lt__plat_read_event(&ev, 0) == LT_OK);
  assert(ev.type == type);
  assert(ev.mod == 0 && ev.key == 0 && ev.ch == 0 && ev.action == 0);
  assert(ev.w == 0 && ev.h == 0 && ev.x == 0 && ev.y == 0);
}

int main(void) {
  struct lt_event ev;

  /* Focus gained and lost with the flag: focus in, focus out. */
  lt__g.input_mode = LT_INPUT_FOCUS;
  push_focus(TRUE);
  push_focus(FALSE);
  expect_focus(LT_EVENT_FOCUS_IN);
  expect_focus(LT_EVENT_FOCUS_OUT);

  /* A focus record without the flag, then 'a': the next event is 'a'. */
  lt__g.input_mode = LT_INPUT_ESC;
  queue_len = queue_pos = 0;
  push_focus(TRUE);
  push_key('a');
  assert(lt__plat_read_event(&ev, 0) == LT_OK);
  assert(ev.type == LT_EVENT_KEY && ev.ch == 'a');
  assert(lt__plat_read_event(&ev, 0) == LT_ERR_NO_EVENT);
  return 0;
}
