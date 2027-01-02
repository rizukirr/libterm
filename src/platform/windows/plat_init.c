#include "internal.h"
#include "platform.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#ifndef LIBTERM_BENCH_WIDTH
#define LIBTERM_BENCH_WIDTH 40
#endif

#ifndef LIBTERM_BENCH_HEIGHT
#define LIBTERM_BENCH_HEIGHT 12
#endif

static HANDLE lt__win_in = INVALID_HANDLE_VALUE;
static HANDLE lt__win_out = INVALID_HANDLE_VALUE;
static DWORD lt__win_in_mode_orig = 0;
static DWORD lt__win_out_mode_orig = 0;
static UINT lt__win_in_cp_orig = 0;
static UINT lt__win_out_cp_orig = 0;
static int lt__win_modes_saved = 0;

static int lt__win_is_bad_handle(HANDLE h) {
  return h == NULL || h == INVALID_HANDLE_VALUE;
}

/* Undo what lt__plat_init changed on the console. The code pages belong to the
 * console, so they outlive the process. */
static void lt__win_restore_console(void) {
  (void)SetConsoleMode(lt__win_in, lt__win_in_mode_orig);
  (void)SetConsoleMode(lt__win_out, lt__win_out_mode_orig);
  if (lt__win_in_cp_orig != 0)
    (void)SetConsoleCP(lt__win_in_cp_orig);
  if (lt__win_out_cp_orig != 0)
    (void)SetConsoleOutputCP(lt__win_out_cp_orig);
}

/* A child process can switch ENABLE_PROCESSED_INPUT back on. The console then
 * raises CTRL_C_EVENT for Ctrl+C and queues no key. Clear the flag again and
 * queue the key. Runs on a system thread, so the lock orders it against
 * lt__plat_shutdown. */
static SRWLOCK lt__win_ctrl_lock = SRWLOCK_INIT;

static BOOL WINAPI lt__win_ctrl_handler(DWORD type) {
  if (type != CTRL_C_EVENT)
    return FALSE;

  BOOL handled = FALSE;
  DWORD mode = 0;
  AcquireSRWLockExclusive(&lt__win_ctrl_lock);
  if (lt__win_modes_saved && GetConsoleMode(lt__win_in, &mode) &&
      (mode & ENABLE_PROCESSED_INPUT)) {
    INPUT_RECORD rec = {0};
    DWORD written = 0;
    rec.EventType = KEY_EVENT;
    rec.Event.KeyEvent.bKeyDown = TRUE;
    rec.Event.KeyEvent.wRepeatCount = 1;
    rec.Event.KeyEvent.wVirtualKeyCode = 'C';
    rec.Event.KeyEvent.uChar.UnicodeChar = 0x03;
    rec.Event.KeyEvent.dwControlKeyState = LEFT_CTRL_PRESSED;
    (void)SetConsoleMode(lt__win_in, mode & ~(DWORD)ENABLE_PROCESSED_INPUT);
    (void)WriteConsoleInputW(lt__win_in, &rec, 1, &written);
    handled = TRUE;
  }
  ReleaseSRWLockExclusive(&lt__win_ctrl_lock);
  return handled;
}

int lt__plat_init(void) {
#if defined(LIBTERM_BENCH_HEADLESS_OUTPUT)
  return LT_OK;
#endif

  lt__win_in = GetStdHandle(STD_INPUT_HANDLE);
  lt__win_out = GetStdHandle(STD_OUTPUT_HANDLE);

  if (lt__win_is_bad_handle(lt__win_in) || lt__win_is_bad_handle(lt__win_out))
    return LT_ERR_INIT_OPEN;

  if (!GetConsoleMode(lt__win_in, &lt__win_in_mode_orig))
    return LT_ERR_INIT_OPEN;

  if (!GetConsoleMode(lt__win_out, &lt__win_out_mode_orig))
    return LT_ERR_INIT_OPEN;

  DWORD in_mode = lt__win_in_mode_orig;
  in_mode &= ~(ENABLE_LINE_INPUT | ENABLE_ECHO_INPUT | ENABLE_PROCESSED_INPUT);
  in_mode |= ENABLE_WINDOW_INPUT;
  in_mode |= ENABLE_EXTENDED_FLAGS;
  in_mode &= ~ENABLE_QUICK_EDIT_MODE;

  if (!SetConsoleMode(lt__win_in, in_mode))
    return LT_ERR_INIT_OPEN;

  DWORD out_mode = lt__win_out_mode_orig;
  out_mode |= ENABLE_VIRTUAL_TERMINAL_PROCESSING | DISABLE_NEWLINE_AUTO_RETURN;
  if (!SetConsoleMode(lt__win_out, out_mode)) {
    (void)SetConsoleMode(lt__win_in, lt__win_in_mode_orig);
    return LT_ERR_INIT_OPEN;
  }

  lt__win_in_cp_orig = GetConsoleCP();
  lt__win_out_cp_orig = GetConsoleOutputCP();
  (void)SetConsoleCP(CP_UTF8);
  (void)SetConsoleOutputCP(CP_UTF8);

  static const char enter_alt[] = "\x1b[?1049h";
  int rc = lt__plat_write(enter_alt, sizeof(enter_alt) - 1);
  if (rc != LT_OK) {
    lt__win_restore_console();
    return LT_ERR_INIT_OPEN;
  }

  /* Cursor hidden by default (termbox2 parity). lt_set_cursor shows it. */
  rc = lt__plat_hide_cursor();
  if (rc != LT_OK) {
    lt__win_restore_console();
    return LT_ERR_INIT_OPEN;
  }

  rc = lt__plat_flush();
  if (rc != LT_OK) {
    lt__win_restore_console();
    return LT_ERR_INIT_OPEN;
  }

  AcquireSRWLockExclusive(&lt__win_ctrl_lock);
  lt__win_modes_saved = 1;
  ReleaseSRWLockExclusive(&lt__win_ctrl_lock);
  (void)SetConsoleCtrlHandler(lt__win_ctrl_handler, TRUE);
  return LT_OK;
}

int lt__plat_init_fd(int ttyfd, int owned) {
  (void)ttyfd;
  (void)owned;
  return LT_ERR_INIT_OPEN; /* fd-based init is POSIX-only */
}

int lt__plat_init_file(const char *path) {
  (void)path;
  return LT_ERR_INIT_OPEN; /* path/fd-based init is POSIX-only */
}

int lt__plat_shutdown(void) {
#if defined(LIBTERM_BENCH_HEADLESS_OUTPUT)
  return LT_OK;
#endif

  (void)SetConsoleCtrlHandler(lt__win_ctrl_handler, FALSE);

  AcquireSRWLockExclusive(&lt__win_ctrl_lock);
  if (lt__win_modes_saved) {
    (void)lt__plat_show_cursor(); /* restore cursor visibility (in alt) */
    static const char leave_alt[] = "\x1b[?1049l";
    (void)lt__plat_write(leave_alt, sizeof(leave_alt) - 1);
    (void)lt__plat_flush();
    lt__win_restore_console();
  }

  lt__win_in = INVALID_HANDLE_VALUE;
  lt__win_out = INVALID_HANDLE_VALUE;
  lt__win_in_mode_orig = 0;
  lt__win_out_mode_orig = 0;
  lt__win_in_cp_orig = 0;
  lt__win_out_cp_orig = 0;
  lt__win_modes_saved = 0;
  ReleaseSRWLockExclusive(&lt__win_ctrl_lock);
  return LT_OK;
}

int lt__plat_get_size(int *w, int *h) {
  if (!w || !h)
    return LT_ERR;

#if defined(LIBTERM_BENCH_HEADLESS_OUTPUT)
  *w = LIBTERM_BENCH_WIDTH;
  *h = LIBTERM_BENCH_HEIGHT;
  return LT_OK;
#endif

  CONSOLE_SCREEN_BUFFER_INFO csbi;
  if (!GetConsoleScreenBufferInfo(lt__win_out, &csbi))
    return LT_ERR;

  *w = csbi.srWindow.Right - csbi.srWindow.Left + 1;
  *h = csbi.srWindow.Bottom - csbi.srWindow.Top + 1;
  return LT_OK;
}

/* Windows console input is not escape-sequence-negotiated, and modern key
 * semantics on Windows are out of scope. Hooks exist so shared code links. */
int lt__plat_kitty_enable(void) { return LT_OK; }
int lt__plat_kitty_disable(void) { return LT_OK; }
