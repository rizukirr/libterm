/* LT_INPUT_FOCUS test: mode 1004 is toggled on the terminal, and focus reports
 * typed into the pty come out of lt_peek_event.
 *
 * POSIX-only, returns 77 (CTest "skip") when no pty is available. */
#define _GNU_SOURCE
#include "libterm/libterm.h"

#include <assert.h>
#include <fcntl.h>
#if defined(__APPLE__)
#include <util.h> /* openpty lives here on macOS (no <pty.h>, no libutil) */
#else
#include <pty.h>
#endif
#include <string.h>
#include <unistd.h>

static int master = -1, slave = -1;
static char buf[4096];
static size_t len;

/* Read what the terminal received so far into buf (non-blocking). */
static void drain(void) {
  len = 0;
  while (len < sizeof(buf) - 1) {
    ssize_t n = read(master, buf + len, sizeof(buf) - 1 - len);
    if (n <= 0)
      break;
    len += (size_t)n;
  }
  buf[len] = '\0';
}

static int count(const char *seq) {
  int n = 0;
  for (const char *p = buf;
       (p = memmem(p, len - (size_t)(p - buf), seq, strlen(seq))) != NULL; p++)
    n++;
  return n;
}

static void type_reports(void) {
  assert(write(master, "\x1b[I\x1b[O", 6) == 6);
}

int main(void) {
  struct winsize ws;
  memset(&ws, 0, sizeof ws);
  ws.ws_row = 24;
  ws.ws_col = 80;

  if (openpty(&master, &slave, NULL, NULL, &ws) != 0)
    return 77; /* skip: no pty */
  assert(fcntl(master, F_SETFL, O_NONBLOCK) == 0);

  /* A session without the flag: no mode 1004, and the reports are no event. */
  assert(lt_init_fd(slave) == LT_OK);
  lt_set_input_mode(LT_INPUT_ESC | LT_INPUT_MOUSE);
  drain();
  assert(count("\x1b[?1004") == 0);
  struct lt_event ev;
  type_reports();
  assert(lt_peek_event(&ev, 100) == LT_ERR_NO_EVENT);
  assert(lt_shutdown() == LT_OK);
  drain();
  assert(count("\x1b[?1004") == 0);

  /* Setting the flag enables the mode once. */
  assert(lt_init_fd(slave) == LT_OK);
  drain();
  lt_set_input_mode(LT_INPUT_ESC | LT_INPUT_FOCUS);
  drain();
  assert(count("\x1b[?1004h") == 1 && count("\x1b[?1004l") == 0);

  /* A mode that keeps the flag writes nothing for focus. */
  lt_set_input_mode(LT_INPUT_ALT | LT_INPUT_FOCUS);
  drain();
  assert(count("\x1b[?1004") == 0);

  /* ESC [ I and ESC [ O: focus in, then focus out. */
  type_reports();
  assert(lt_peek_event(&ev, 1000) == LT_OK && ev.type == LT_EVENT_FOCUS_IN);
  assert(lt_peek_event(&ev, 1000) == LT_OK && ev.type == LT_EVENT_FOCUS_OUT);

  /* Clearing the flag disables the mode, and the reports are no event. */
  lt_set_input_mode(LT_INPUT_ESC);
  drain();
  assert(count("\x1b[?1004l") == 1 && count("\x1b[?1004h") == 0);
  type_reports();
  assert(lt_peek_event(&ev, 100) == LT_ERR_NO_EVENT);

  /* Shutdown with the flag set disables the mode. */
  lt_set_input_mode(LT_INPUT_ESC | LT_INPUT_FOCUS);
  drain();
  assert(lt_shutdown() == LT_OK);
  drain();
  assert(count("\x1b[?1004l") == 1);

  close(slave);
  close(master);
  return 0;
}
