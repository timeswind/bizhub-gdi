/*
 * bizhub-gdi: CUPS filter for the Konica Minolta bizhub 206/226/246 GDI mode.
 *
 * Copyright (C) 2026 Mingtian Yang
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Reads CUPS raster and writes the copier's GDI job format, as read from
 * Konica's Windows driver (ARGo.dll / ARGe.dll):
 *
 *   ESC%-12345X@PJL, DRIVERTYPE=GDI, COMPRESS=JBIG, USERNAME, HOLD
 *   per page: MEDIATYPE, MEDIASOURCE, PAGESTATUS=START, ORIENTATION, COPIES,
 *             QTY, DUPLEX[, BINDING], RESOLUTION, PAPERWIDTH, PAPERLENGTH
 *             (pixels of the full sheet), PAPER, then one single-stripe JBIG
 *             image (order 3, options LRLTWO|TPBON, MX=0) in chunks of at
 *             most 32 KB, each preceded by IMAGELEN=<n>, then PAGESTATUS=END
 *   @PJL EOJ, ESC%-12345X
 *
 * In 2-sided jobs the back of each sheet (even pages) is sent rotated 180 degrees.
 *
 * Usage (run by CUPS): bizhub-gdi job user title copies options [file]
 */
#include <cups/cups.h>
#include <cups/raster.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "vendor/jbigkit/jbig.h"

#define CHUNK 0x8000

typedef struct { unsigned char *data; size_t len, cap; } buf_t;

static void buf_add(unsigned char *start, size_t len, void *file)
{
  buf_t *b = file;
  if (b->len + len > b->cap) {
    b->cap = (b->len + len) * 2;
    b->data = realloc(b->data, b->cap);
    if (!b->data) { fputs("ERROR: bizhub-gdi: out of memory\n", stderr); exit(1); }
  }
  memcpy(b->data + b->len, start, len);
  b->len += len;
}

/* Paper names the driver sends, by portrait size in points. */
static const char *paper_name(unsigned w, unsigned h)
{
  static const struct { unsigned w, h; const char *name; } sizes[] = {
    {842, 1191, "A3"}, {595, 842, "A4"}, {420, 595, "A5"}, {297, 420, "A6"},
    {729, 1032, "JISB4"}, {516, 729, "JISB5"}, {612, 792, "LETTER"},
    {612, 1008, "LEGAL"}, {792, 1224, "LEDGER"}, {522, 756, "EXECUTIVE"},
  };
  if (w > h) { unsigned t = w; w = h; h = t; }
  for (size_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++)
    if (abs((int)w - (int)sizes[i].w) <= 3 && abs((int)h - (int)sizes[i].h) <= 3)
      return sizes[i].name;
  return "A4";
}

/* Is pixel x of a raster line black? Handles 1-bit and 8-bit, black- or white-is-one. */
static int is_black(const cups_page_header2_t *h, const unsigned char *line, unsigned x)
{
  int white_is_one = h->cupsColorSpace == CUPS_CSPACE_W || h->cupsColorSpace == CUPS_CSPACE_SW;
  int v;
  if (h->cupsBitsPerPixel == 1)
    v = (line[x >> 3] >> (7 - (x & 7))) & 1;
  else
    v = line[x * (h->cupsBitsPerPixel / 8)] >= 128;
  return white_is_one ? !v : v;
}

int main(int argc, char *argv[])
{
  if (argc < 6 || argc > 7) {
    fputs("Usage: bizhub-gdi job user title copies options [file]\n", stderr);
    return 1;
  }
  int fd = 0;
  if (argc == 7 && (fd = open(argv[6], O_RDONLY)) < 0) {
    perror("ERROR: bizhub-gdi: open");
    return 1;
  }

  cups_option_t *options = NULL;
  int num_options = cupsParseOptions(argv[5], 0, &options);
  const char *slot = cupsGetOption("InputSlot", num_options, options);
  const char *source = "AUTO";
  if (slot && !strcasecmp(slot, "TRAY1")) source = "TRAY1";
  else if (slot && !strcasecmp(slot, "MANUALFEED")) source = "MANUALFEED";
  int copies = atoi(argv[4]) > 0 ? atoi(argv[4]) : 1;
  const char *user = argv[2][0] ? argv[2] : "mac";

  printf("\033%%-12345X@PJL\r\n");
  printf("@PJL SET DRIVERTYPE=GDI\r\n");
  printf("@PJL SET COMPRESS=JBIG\r\n");
  printf("@PJL SET USERNAME=%.32s\r\n", user);
  printf("@PJL SET HOLD=OFF\r\n");

  cups_raster_t *ras = cupsRasterOpen(fd, CUPS_RASTER_READ);
  cups_page_header2_t h;
  int page = 0;
  while (cupsRasterReadHeader2(ras, &h)) {
    page++;
    unsigned dpi_x = h.HWResolution[0], dpi_y = h.HWResolution[1];
    unsigned w = h.cupsWidth, hgt = h.cupsHeight;

    /* The copier wants the whole sheet (it picks the paper from the image size),
       but CUPS may send only the printable area. Put it back at its true position. */
    unsigned sheet_w = (unsigned)(h.PageSize[0] * dpi_x / 72.0 + 0.5);
    unsigned sheet_h = (unsigned)(h.PageSize[1] * dpi_y / 72.0 + 0.5);
    unsigned dx = (unsigned)(h.ImagingBoundingBox[0] * dpi_x / 72.0 + 0.5);
    unsigned dy = h.ImagingBoundingBox[3]
      ? (unsigned)((h.PageSize[1] - h.ImagingBoundingBox[3]) * dpi_y / 72.0 + 0.5) : 0;
    if (w + dx > sheet_w || hgt + dy > sheet_h) { sheet_w = w; sheet_h = hgt; dx = dy = 0; }

    /* In 2-sided jobs the copier expects the back of each sheet rotated 180
       degrees, for both long- and short-edge binding (checked on paper). */
    int rotate = h.Duplex && page % 2 == 0;

    size_t out_bpl = (sheet_w + 7) / 8;
    unsigned char *bitmap = calloc(out_bpl, sheet_h);
    unsigned char *line = malloc(h.cupsBytesPerLine);
    if (!bitmap || !line) { fputs("ERROR: bizhub-gdi: out of memory\n", stderr); return 1; }
    for (unsigned y = 0; y < hgt; y++) {
      if (cupsRasterReadPixels(ras, line, h.cupsBytesPerLine) != h.cupsBytesPerLine) {
        fputs("ERROR: bizhub-gdi: short raster page\n", stderr);
        return 1;
      }
      unsigned sy = rotate ? sheet_h - 1 - (y + dy) : y + dy;
      unsigned char *row = bitmap + (size_t)sy * out_bpl;
      for (unsigned x = 0; x < w; x++)
        if (is_black(&h, line, x)) {
          unsigned sx = rotate ? sheet_w - 1 - (x + dx) : x + dx;
          row[sx >> 3] |= 0x80 >> (sx & 7);
        }
    }
    free(line);

    buf_t bie = {0};
    struct jbg_enc_state se;
    unsigned char *planes[1] = {bitmap};
    jbg_enc_init(&se, sheet_w, sheet_h, 1, planes, buf_add, &bie);
    jbg_enc_layers(&se, 0);
    jbg_enc_options(&se, JBG_ILEAVE | JBG_SMID, JBG_LRLTWO | JBG_TPBON, sheet_h, 0, -1);
    jbg_enc_out(&se);
    jbg_enc_free(&se);
    free(bitmap);

    printf("@PJL SET MEDIATYPE=PLAIN\r\n");
    printf("@PJL SET MEDIASOURCE=%s\r\n", source);
    printf("@PJL SET PAGESTATUS=START\r\n");
    printf("@PJL SET ORIENTATION=PORTRAIT\r\n");
    printf("@PJL SET COPIES=%d\r\n", copies);
    printf("@PJL SET QTY=1\r\n");
    if (h.Duplex) {
      printf("@PJL SET DUPLEX=ON\r\n");
      printf("@PJL SET BINDING=%s\r\n", h.Tumble ? "SHORTEDGE" : "LONGEDGE");
    } else {
      printf("@PJL SET DUPLEX=OFF\r\n");
    }
    printf("@PJL SET RESOLUTION=%u\r\n", dpi_x);
    printf("@PJL SET PAPERWIDTH=%u\r\n", sheet_w);
    printf("@PJL SET PAPERLENGTH=%u\r\n", sheet_h);
    printf("@PJL SET PAPER=%s\r\n", paper_name(h.PageSize[0], h.PageSize[1]));
    for (size_t off = 0; off < bie.len; off += CHUNK) {
      size_t n = bie.len - off < CHUNK ? bie.len - off : CHUNK;
      printf("@PJL SET IMAGELEN=%zu\r\n", n);
      fwrite(bie.data + off, 1, n, stdout);
    }
    printf("@PJL SET PAGESTATUS=END\r\n");
    fflush(stdout);
    free(bie.data);
    fprintf(stderr, "PAGE: %d 1\n", page);
    fprintf(stderr, "INFO: bizhub-gdi: page %d: %ux%u at %u dpi\n", page, sheet_w, sheet_h, dpi_x);
  }
  cupsRasterClose(ras);

  printf("@PJL EOJ\r\n");
  printf("\033%%-12345X\r\n");
  fflush(stdout);
  return 0;
}
