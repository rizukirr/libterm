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

/* Drain available bytes from fd into buf (non-blocking). Returns total read. */
static size_t drain(int fd, char *buf, size_t cap) {
  size_t total = 0;
  int fl = fcntl(fd, F_GETFL, 0);
  fcntl(fd, F_SETFL, fl | O_NONBLOCK);
  for (;;) {
    if (total >= cap)
      break;
    ssize_t n = read(fd, buf + total, cap - total);
    if (n <= 0)
      break;
    total += (size_t)n;
  }
  return total;
}

static int has(const char *buf, size_t n, const char *seq) {
  return memmem(buf, n, seq, strlen(seq)) != NULL;
}

int main(void) {
  struct winsize ws;
  memset(&ws, 0, sizeof ws);
  ws.ws_row = 24;
  ws.ws_col = 80;

  int master, slave;
  if (openpty(&master, &slave, NULL, NULL, &ws) != 0)
    return 77; /* skip: no pty */
  if (lt_init_fd(slave) != LT_OK)
    return 77;

  char buf[4096];
  (void)drain(master, buf, sizeof(buf));

  /* LT_INPUT_MOUSE asks for button-event tracking (1002), so a drag with a
   * held button is reported. Plain 1000 reports press and release only. */
  lt_set_input_mode(LT_INPUT_ESC | LT_INPUT_MOUSE);
  size_t n = drain(master, buf, sizeof(buf));
  assert(has(buf, n, "\x1b[?1002h"));
  assert(has(buf, n, "\x1b[?1006h"));
  assert(!has(buf, n, "\x1b[?1000h"));

  /* Clearing the flag turns the same mode off. */
  lt_set_input_mode(LT_INPUT_ESC);
  n = drain(master, buf, sizeof(buf));
  assert(has(buf, n, "\x1b[?1002l"));
  assert(has(buf, n, "\x1b[?1006l"));

  /* Shutdown turns it off as well. */
  lt_set_input_mode(LT_INPUT_ESC | LT_INPUT_MOUSE);
  (void)drain(master, buf, sizeof(buf));
  lt_shutdown();
  n = drain(master, buf, sizeof(buf));
  assert(has(buf, n, "\x1b[?1002l"));

  close(master);
  return 0;
}
