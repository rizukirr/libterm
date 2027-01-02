/* Scroll detection through a pty pair. A small terminal emulator replays the
 * emitted bytes, and after every present its screen must equal the back buffer:
 * glyph, foreground and background. */
#define _GNU_SOURCE
#include "libterm/libterm.h"
#include <assert.h>
#include <fcntl.h>
#if defined(__APPLE__)
#include <util.h>
#else
#include <pty.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

/* Small enough that a full repaint fits the pty buffer on macOS. */
enum { W = 16, H = 10 };
#define HAN 0x597Du /* two columns, E5 A5 BD */

struct cell {
  unsigned ch, fg, bg;
};
static struct cell scr[H][W];
static int cx, cy, top, bot = H - 1;
static unsigned cfg, cbg;
static int scrolls; /* lines scrolled since the last reset */

/* Shift the region by one line. Exposed cells take the current background, as
 * on terminals with background color erase. */
static void shift(int up) {
  if (up)
    memmove(scr[top], scr[top + 1], (size_t)(bot - top) * sizeof(scr[0]));
  else
    memmove(scr[top + 1], scr[top], (size_t)(bot - top) * sizeof(scr[0]));
  for (int x = 0; x < W; x++)
    scr[up ? bot : top][x] = (struct cell){' ', 0, cbg};
  scrolls++;
}

static void feed(const unsigned char *b, size_t n) {
  for (size_t i = 0; i < n;) {
    if (b[i] == '\n') {
      if (cy == bot)
        shift(1);
      else
        cy++;
      i++;
    } else if (b[i] == 0x1b && b[i + 1] == 'M') {
      if (cy == top)
        shift(0);
      else
        cy--;
      i += 2;
    } else if (b[i] == 0x1b) {
      assert(b[i + 1] == '[');
      i += 2;
      if (b[i] == '?') { /* synchronized output */
        while (b[i] != 'h' && b[i] != 'l')
          i++;
        i++;
        continue;
      }
      int p[16] = {0}, np = 1;
      for (; b[i] == ';' || (b[i] >= '0' && b[i] <= '9'); i++) {
        if (b[i] == ';')
          np++;
        else
          p[np - 1] = p[np - 1] * 10 + (b[i] - '0');
        assert(np <= 16);
      }
      unsigned char final = b[i++];
      if (final == 'H') {
        cy = p[0] - 1;
        cx = p[1] - 1;
      } else if (final == 'r') {
        top = p[0] ? p[0] - 1 : 0;
        bot = p[1] ? p[1] - 1 : H - 1;
        cx = cy = 0;
      } else {
        assert(final == 'm');
        for (int k = 0; k < np; k++) {
          if (p[k] == 0)
            cfg = cbg = 0;
          else if (p[k] >= 30 && p[k] <= 37)
            cfg = (unsigned)p[k] - 29;
          else if (p[k] == 39)
            cfg = 0;
          else if (p[k] >= 40 && p[k] <= 47)
            cbg = (unsigned)p[k] - 39;
          else if (p[k] == 49)
            cbg = 0;
          else
            assert(!"unexpected SGR");
        }
      }
    } else {
      unsigned ch = b[i] < 0x80 ? b[i] : HAN;
      i += ch == HAN ? 3 : 1;
      assert(cy >= 0 && cy < H && cx >= 0 && cx < W);
      scr[cy][cx++] = (struct cell){ch, cfg, cbg};
      if (ch == HAN) {
        assert(cx < W);
        scr[cy][cx++] = (struct cell){0xFFFFFFFFu, cfg, cbg};
      }
    }
  }
}

/* Present, replay, compare. Returns the number of bytes emitted. */
static size_t show(int master) {
  static unsigned char b[65536];
  size_t n = 0;
  assert(lt_present() == LT_OK);
  for (ssize_t r; (r = read(master, b + n, sizeof(b) - n)) > 0;)
    n += (size_t)r;
  feed(b, n);
  assert(top == 0 && bot == H - 1); /* the scroll region is always reset */
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++) {
      struct lt_cell c;
      assert(lt_get_cell(x, y, &c) == LT_OK);
      if (scr[y][x].ch != c.ch || scr[y][x].fg != c.fg ||
          scr[y][x].bg != c.bg) {
        fprintf(stderr, "(%d,%d): U+%04X on screen, U+%04X expected\n", x, y,
                scr[y][x].ch, c.ch);
        abort();
      }
    }
  return n;
}

/* A line of text that differs for every id. */
static void line(int y, int id) {
  for (int x = 0; x < W; x++)
    lt_set_cell(x, y, 'a' + (unsigned)(id * 7 + x * (id % 5 + 1)) % 26, 0, 0);
}

static unsigned seed = 1;
static int rnd(int n) {
  seed = seed * 1103515245u + 12345u;
  return (int)((seed >> 16) % (unsigned)n);
}

int main(void) {
  struct winsize ws = {.ws_row = H, .ws_col = W};
  int master, slave;
  if (openpty(&master, &slave, NULL, NULL, &ws) != 0)
    return 77; /* skip: no pty */
  if (lt_init_fd(slave) != LT_OK)
    return 77;
  fcntl(master, F_SETFL, fcntl(master, F_GETFL, 0) | O_NONBLOCK);
  char skip[256];
  while (read(master, skip, sizeof(skip)) > 0) {
  }
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++)
      scr[y][x].ch = ' ';

  for (int y = 0; y < H; y++)
    line(y, y);
  size_t full = show(master);

  /* Whole screen up by one: one line scrolled, far less than a repaint. */
  for (int y = 0; y < H; y++)
    line(y, y + 1);
  scrolls = 0;
  assert(show(master) < full / 2 && scrolls == 1);

  /* Back down by three. */
  for (int y = 0; y < H; y++)
    line(y, y - 2 + 100 * (y < 3));
  scrolls = 0;
  show(master);
  assert(scrolls == 3);

  /* A changing header and footer stay put, the rows between move up. */
  for (int y = 1; y < H - 1; y++)
    line(y, 40 + y);
  show(master);
  line(0, 90);
  line(H - 1, 91);
  for (int y = 1; y < H - 1; y++)
    line(y, 41 + y);
  scrolls = 0;
  show(master);
  assert(scrolls == 1);

  /* One changed cell never scrolls. */
  lt_set_cell(3, 3, '#', 0, 0);
  scrolls = 0;
  show(master);
  assert(scrolls == 0);

  /* lt_invalidate repaints everything and never scrolls. */
  for (int y = 0; y < H; y++)
    line(y, 60 + y);
  show(master);
  for (int y = 0; y < H; y++)
    line(y, 61 + y);
  lt_invalidate();
  scrolls = 0;
  show(master);
  assert(scrolls == 0);

  /* Random moves of random blocks mixed with edits, colors, wide characters
   * and blank rows: the screen always matches. */
  int total = 0;
  for (int f = 0; f < 20000; f++) {
    struct lt_cell old[H][W];
    for (int y = 0; y < H; y++)
      for (int x = 0; x < W; x++)
        lt_get_cell(x, y, &old[y][x]);
    int a = rnd(H), z = a + rnd(H - a), by = rnd(7) - 3;
    for (int y = a; y <= z; y++) {
      int src = y + by;
      if (src < a || src > z) {
        if (rnd(4))
          line(y, rnd(500));
        else
          for (int x = 0; x < W; x++)
            lt_set_cell(x, y, ' ', 0, (lt_attr)rnd(3));
        continue;
      }
      for (int x = 0; x < W; x++)
        if (old[src][x].ch != 0xFFFFFFFFu)
          lt_set_cell(x, y, old[src][x].ch, old[src][x].fg, old[src][x].bg);
    }
    for (int k = rnd(4); k > 0; k--)
      lt_set_cell(rnd(W - 1), rnd(H), rnd(3) ? 'A' + (unsigned)rnd(26) : HAN,
                  (lt_attr)rnd(9), (lt_attr)rnd(9));
    scrolls = 0;
    show(master);
    total += scrolls;
  }
  assert(total > 1000); /* the random part does exercise scrolling */

  lt_shutdown();
  close(master);
  return 0;
}
