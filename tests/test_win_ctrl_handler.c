/* White-box test for the Windows console control handler and for restoring the
 * console: plat_init.c is compiled in with the console calls stubbed, so no
 * console is needed. */
#include "libterm/libterm.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <assert.h>
#include <stdint.h>
#include <string.h>

static PHANDLER_ROUTINE registered = NULL;
static int add_calls = 0, remove_calls = 0;

static BOOL WINAPI stub_set_ctrl_handler(PHANDLER_ROUTINE fn, BOOL add) {
  if (add) {
    registered = fn;
    add_calls++;
  } else {
    assert(fn == registered);
    registered = NULL;
    remove_calls++;
  }
  return TRUE;
}
static HANDLE WINAPI stub_get_std_handle(DWORD which) {
  return (HANDLE)(uintptr_t)(which == STD_INPUT_HANDLE ? 0x10 : 0x20);
}
#define STUB_IN ((HANDLE)(uintptr_t)0x10)
static DWORD in_mode =
    ENABLE_PROCESSED_INPUT | ENABLE_LINE_INPUT | ENABLE_ECHO_INPUT;
static INPUT_RECORD queued;
static int queued_calls = 0;

static BOOL WINAPI stub_get_console_mode(HANDLE h, LPDWORD mode) {
  *mode = (h == STUB_IN) ? in_mode : 0;
  return TRUE;
}
static BOOL WINAPI stub_set_console_mode(HANDLE h, DWORD mode) {
  if (h == STUB_IN)
    in_mode = mode;
  return TRUE;
}
static BOOL WINAPI stub_write_console_input(HANDLE h, const INPUT_RECORD *rec,
                                            DWORD n, LPDWORD written) {
  assert(h == STUB_IN);
  assert(n == 1);
  queued = *rec;
  queued_calls++;
  *written = 1;
  return TRUE;
}
static UINT in_cp = 850, out_cp = 437;
static UINT WINAPI stub_get_in_cp(void) { return in_cp; }
static UINT WINAPI stub_get_out_cp(void) { return out_cp; }
static BOOL WINAPI stub_set_in_cp(UINT cp) {
  in_cp = cp;
  return TRUE;
}
static BOOL WINAPI stub_set_out_cp(UINT cp) {
  out_cp = cp;
  return TRUE;
}
static int write_rc = LT_OK;
static int stub_ok_write(const char *b, size_t n) {
  (void)b;
  (void)n;
  return write_rc;
}
static int stub_ok(void) { return LT_OK; }

#define SetConsoleCtrlHandler stub_set_ctrl_handler
#define GetStdHandle stub_get_std_handle
#define GetConsoleMode stub_get_console_mode
#define SetConsoleMode stub_set_console_mode
#define WriteConsoleInputW stub_write_console_input
#define GetConsoleCP stub_get_in_cp
#define GetConsoleOutputCP stub_get_out_cp
#define SetConsoleCP stub_set_in_cp
#define SetConsoleOutputCP stub_set_out_cp
#define lt__plat_write stub_ok_write
#define lt__plat_flush stub_ok
#define lt__plat_hide_cursor stub_ok
#define lt__plat_show_cursor stub_ok
#include "platform/windows/plat_init.c"

int main(void) {
  const DWORD orig_mode = in_mode;

  assert(lt__plat_init() == LT_OK);
  assert(add_calls == 1);
  assert(registered != NULL);
  assert(!(in_mode & ENABLE_PROCESSED_INPUT));
  PHANDLER_ROUTINE handler = registered;

  /* Processed input off: not consumed. */
  assert(handler(CTRL_C_EVENT) == FALSE);
  assert(queued_calls == 0);

  /* Processed input back on: flag cleared, one Ctrl+C key-down queued. */
  in_mode |= ENABLE_PROCESSED_INPUT;
  assert(handler(CTRL_C_EVENT) == TRUE);
  assert(!(in_mode & ENABLE_PROCESSED_INPUT));
  assert(queued_calls == 1);
  assert(queued.EventType == KEY_EVENT);
  assert(queued.Event.KeyEvent.bKeyDown);
  assert(queued.Event.KeyEvent.wRepeatCount == 1);
  assert(queued.Event.KeyEvent.wVirtualKeyCode == 'C');
  assert(queued.Event.KeyEvent.uChar.UnicodeChar == 0x03);
  assert(queued.Event.KeyEvent.dwControlKeyState == LEFT_CTRL_PRESSED);

  assert(handler(CTRL_C_EVENT) == FALSE);
  assert(queued_calls == 1);

  /* Nothing else is consumed. */
  in_mode |= ENABLE_PROCESSED_INPUT;
  assert(handler(CTRL_BREAK_EVENT) == FALSE);
  assert(handler(CTRL_CLOSE_EVENT) == FALSE);
  assert(handler(CTRL_LOGOFF_EVENT) == FALSE);
  assert(handler(CTRL_SHUTDOWN_EVENT) == FALSE);
  assert(in_mode & ENABLE_PROCESSED_INPUT);
  assert(queued_calls == 1);

  assert(lt__plat_shutdown() == LT_OK);
  assert(remove_calls == 1);
  assert(registered == NULL);
  assert(in_mode == orig_mode);

  /* After shutdown the handler does nothing. */
  assert(handler(CTRL_C_EVENT) == FALSE);
  assert(in_mode == orig_mode);
  assert(queued_calls == 1);

  assert(lt__plat_init() == LT_OK);
  assert(add_calls == 2);
  assert(lt__plat_shutdown() == LT_OK);
  assert(remove_calls == 2);

  /* Code pages 850 and 437: UTF-8 while running, restored by shutdown. */
  assert(lt__plat_init() == LT_OK);
  assert(in_cp == CP_UTF8 && out_cp == CP_UTF8);
  assert(lt__plat_shutdown() == LT_OK);
  assert(in_cp == 850 && out_cp == 437);

  /* Init fails at the first write: modes and code pages restored. */
  write_rc = LT_ERR;
  assert(lt__plat_init() == LT_ERR_INIT_OPEN);
  assert(in_mode == orig_mode);
  assert(in_cp == 850 && out_cp == 437);
  return 0;
}
