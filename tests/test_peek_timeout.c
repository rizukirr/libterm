/* lt_peek_event timeout test: a key that yields no event, held down, must not
 * extend the wait.
 *
 * POSIX-only, returns 77 (CTest "skip") when no pty is available. */
#define _DEFAULT_SOURCE
#include "libterm/libterm.h"

#include <assert.h>
#if defined(__APPLE__)
#include <util.h> /* openpty lives here on macOS (no <pty.h>, no libutil) */
#else
#include <pty.h>
#endif
#include <signal.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static long long now_ms(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

int main(void) {
  static const char f13[] = "\x1b[57376;1:2u"; /* kitty F13, repeat */
  int master = -1, slave = -1;
  struct winsize ws;
  memset(&ws, 0, sizeof ws);
  ws.ws_row = 24;
  ws.ws_col = 80;

  if (openpty(&master, &slave, NULL, NULL, &ws) != 0)
    return 77; /* CTest skip */
  assert(lt_init_fd(slave) == LT_OK);

  /* F13 every 20 ms for 3 s, peek of 200 ms: no event, well before 3 s. */
  pid_t pid = fork();
  assert(pid >= 0);
  if (pid == 0) {
    for (int i = 0; i < 150; i++) {
      if (write(master, f13, sizeof(f13) - 1) < 0)
        _exit(1);
      usleep(20000);
    }
    _exit(0);
  }
  struct lt_event ev;
  long long start = now_ms();
  int rc = lt_peek_event(&ev, 200);
  long long elapsed = now_ms() - start;
  kill(pid, SIGKILL);
  waitpid(pid, NULL, 0);
  assert(rc == LT_ERR_NO_EVENT);
  assert(elapsed >= 190 && elapsed < 2000);

  /* F13 and then 'a', both queued, peek of 0 ms: 'a' is still delivered. */
  while (lt_peek_event(&ev, 100) == LT_OK) {
  }
  assert(write(master, "\x1b[57376ua", 9) == 9);
  usleep(50000);
  assert(lt_peek_event(&ev, 0) == LT_OK && ev.ch == 'a');

  assert(lt_shutdown() == LT_OK);
  close(slave);
  close(master);
  return 0;
}
