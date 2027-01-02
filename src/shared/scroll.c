/*
 * libterm: vertical scroll detection for lt_present.
 *
 * When rows of the front buffer reappear shifted in the back buffer, the
 * terminal can move them itself and only the exposed rows need painting.
 */
#include "internal.h"
#include "platform.h"
#include <string.h>

/* Unmatched rows tolerated inside a moved block, such as a highlighted line
 * that stays in place. The diff repaints them. */
#define LT__SCROLL_MAX_GAP 2
/* Cells a scroll must save to be worth its escape sequences. */
#define LT__SCROLL_MIN_GAIN 48

/* Cells sampled, from the first changed one, to tell a moved row from a row
 * with a few updated cells. */
#define LT__SCROLL_SAMPLE 32

static bool lt__cell_eq(const struct lt_cell *a, const struct lt_cell *b) {
  return memcmp(a, b, sizeof(*a)) == 0;
}

static bool lt__row_eq(const struct lt_cell *a, const struct lt_cell *b) {
  return memcmp(a, b, (size_t)lt__g.width * sizeof(*a)) == 0;
}

static struct lt_cell *lt__row(struct lt_cell *buf, int y) {
  return buf + (size_t)y * (size_t)lt__g.width;
}

/* Cells of back row y that differ from `old`, or from a blank row if NULL. */
static int lt__row_cost(int y, const struct lt_cell *old) {
  static const struct lt_cell blank = {
      .ch = ' ', .fg = LT_DEFAULT, .bg = LT_DEFAULT};
  const struct lt_cell *row = lt__row(lt__g.back, y);
  int n = 0;
  for (int x = 0; x < lt__g.width; x++)
    n += !lt__cell_eq(&row[x], old ? &old[x] : &blank);
  return n;
}

/* Last row of the block starting at `top` that moved by `by` rows, or -1 when
 * row `top` itself did not. `to` and `from` are the buffers such that
 * to[y] == from[y + by]. */
static int lt__block_end(struct lt_cell *to, struct lt_cell *from, int top,
                         int by) {
  int last = -1;
  for (int y = top; y + by < lt__g.height; y++) {
    if (lt__row_eq(lt__row(to, y), lt__row(from, y + by)))
      last = y;
    else if (last < 0 || y - last > LT__SCROLL_MAX_GAP)
      break;
  }
  return last;
}

/* Whether moving rows top..bot by `by` leaves fewer cells to paint. */
static bool lt__scroll_pays(int top, int bot, int by, bool up) {
  int after = LT__SCROLL_MIN_GAIN, before = 0;
  for (int y = top; y <= bot; y++) {
    int src = up ? y + by : y - by;
    after += lt__row_cost(
        y, src >= top && src <= bot ? lt__row(lt__g.front, src) : NULL);
  }
  for (int y = top; y <= bot && before <= after; y++)
    before += lt__row_cost(y, lt__row(lt__g.front, y));
  return before > after;
}

static int lt__scroll_emit(int top, int bot, int by, bool up) {
  const bool region = top > 0 || bot < lt__g.height - 1;
  int rc;

  /* Terminals with background color erase fill the exposed rows with the
   * current background. Reset it, so they are blank everywhere. */
  if ((rc = lt__plat_write("\x1b[m", 3)) != LT_OK)
    return rc;
  lt__g.cur_fg = lt__g.cur_bg = lt__g.cur_attrs = 0xFFFFFFFF;

  if (region) {
    char buf[32] = "\x1b[";
    int n = 2;
    n += lt__write_uint(buf + n, top + 1);
    buf[n++] = ';';
    n += lt__write_uint(buf + n, bot + 1);
    buf[n++] = 'r';
    if ((rc = lt__plat_write(buf, (size_t)n)) != LT_OK)
      return rc;
  }

  /* LF on the bottom margin and ESC M on the top one scroll on every VT100
   * descendant. CSI S and CSI T are missing on the Linux console. */
  if ((rc = lt__plat_move_cursor(0, up ? bot : top)) != LT_OK)
    return rc;
  for (int i = 0; i < by; i++)
    if ((rc = up ? lt__plat_write("\n", 1) : lt__plat_write("\x1bM", 2)) !=
        LT_OK)
      return rc;

  if (region && (rc = lt__plat_write("\x1b[r", 3)) != LT_OK)
    return rc;
  lt__g.cur_x = -1;
  lt__g.cur_y = -1;
  return LT_OK;
}

static int lt__scroll_apply(int top, int bot, int by, bool up) {
  int rc = lt__scroll_emit(top, bot, by, up);
  if (rc != LT_OK)
    return rc;

  const size_t w = (size_t)lt__g.width;
  const size_t kept = (size_t)(bot - top + 1 - by) * w * sizeof(struct lt_cell);
  struct lt_cell *first = lt__row(lt__g.front, top);
  struct lt_cell *shifted = lt__row(lt__g.front, top + by);
  if (up)
    memmove(first, shifted, kept);
  else
    memmove(shifted, first, kept);
  lt__buffer_clear(up ? lt__row(lt__g.front, bot + 1 - by) : first,
                   by * lt__g.width, LT_DEFAULT, LT_DEFAULT);
  for (int y = top; y <= bot; y++)
    lt__g.dirty_rows[y] = true;
  return LT_OK;
}

int lt__scroll_try(int top, int x, bool *scrolled) {
  *scrolled = false;
  const struct lt_cell *back = lt__row(lt__g.back, top);
  const struct lt_cell *front = lt__row(lt__g.front, top);

  /* A row with few changes is cheap to paint. Skip the search. */
  int sample = lt__g.width - x, changed = 0;
  if (sample > LT__SCROLL_SAMPLE)
    sample = LT__SCROLL_SAMPLE;
  for (int i = x; i < x + sample; i++)
    changed += !lt__cell_eq(&back[i], &front[i]);
  if (changed * 4 < sample)
    return LT_OK;

  /* Up: this row used to be `by` rows lower. Down: the old content of this row
   * is now `by` rows lower. Nearly every pair differs, and comparing the cell
   * that changed is enough to tell. */
  for (int by = 1; top + by < lt__g.height; by++) {
    const size_t off = (size_t)by * (size_t)lt__g.width;
    bool up = lt__cell_eq(&back[x], &front[off + (size_t)x]) &&
              lt__row_eq(back, front + off);
    bool down = !up && lt__cell_eq(&front[x], &back[off + (size_t)x]) &&
                lt__row_eq(front, back + off);
    if (!up && !down)
      continue;

    int bot = lt__block_end(up ? lt__g.back : lt__g.front,
                            up ? lt__g.front : lt__g.back, top, by) +
              by;
    /* One candidate per row keeps the work bounded on repetitive screens. */
    if (!lt__scroll_pays(top, bot, by, up))
      return LT_OK;
    *scrolled = true;
    return lt__scroll_apply(top, bot, by, up);
  }
  return LT_OK;
}
