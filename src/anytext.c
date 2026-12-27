/* Words in any alphabet, drawn by the system (anytext.h): Android's Canvas, Windows' GDI, Pango on Linux. Each picks fonts that have the letters by itself, and
 * joins and orders them as their language wants it. */
#include "anytext.h"

#include <stdlib.h>
#include <string.h>

uint8_t *(*anytext_android)(const char *s, int size, int *w, int *h, int *base);

#if defined(_WIN32)
#include <windows.h>

uint8_t *anytext(const char *s, int size, int *w, int *h, int *base) {
  wchar_t t[512];
  const int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, t, 512) - 1;
  HDC dc = n > 0 ? CreateCompatibleDC(NULL) : NULL;
  uint8_t *out = NULL;
  if (!dc) return NULL;
  HFONT font = CreateFontW(-size, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI");
  HGDIOBJ old = SelectObject(dc, font);
  SIZE e = { 0, 0 };
  TEXTMETRICW m;
  if (GetTextExtentPoint32W(dc, t, n, &e) && GetTextMetricsW(dc, &m) && e.cx > 0 && e.cy > 0) {
    *w = (e.cx < ANYTEXT_WIDE ? (int)e.cx : ANYTEXT_WIDE) + 2 * ANYTEXT_PAD, *h = (int)e.cy, *base = (int)m.tmAscent;
    BITMAPINFO b = { .bmiHeader = { sizeof b.bmiHeader, *w, -*h, 1, 32, BI_RGB } };
    void *px = NULL;
    HBITMAP bmp = CreateDIBSection(dc, &b, DIB_RGB_COLORS, &px, NULL, 0);
    if (bmp && (out = malloc((size_t)*w * *h))) {
      HGDIOBJ was = SelectObject(dc, bmp);
      memset(px, 0, (size_t)*w * *h * 4);
      SetTextColor(dc, RGB(255, 255, 255)), SetBkMode(dc, TRANSPARENT);
      TextOutW(dc, ANYTEXT_PAD, 0, t, n), GdiFlush();
      for (size_t i = 0; i < (size_t)*w * *h; ++i) out[i] = ((uint8_t *)px)[4 * i + 1]; /* (white on black: any colour is how strong it is) */
      SelectObject(dc, was);
    }
    if (bmp) DeleteObject(bmp);
  }
  SelectObject(dc, old), DeleteObject(font), DeleteDC(dc);
  return out;
}

#elif defined(__linux__) && !defined(__ANDROID__)
#include <dlfcn.h>

/* Pango with Cairo, which every desktop has: loaded when the first such word comes, so that the game starts without it too */
static struct {
  void *(*surface)(int format, int w, int h), *(*cairo)(void *surface), (*cairo_off)(void *), (*surface_off)(void *), (*flush)(void *);
  uint8_t *(*data)(void *);
  int (*stride)(void *), (*bad)(void *);
  void (*move)(void *cairo, double x, double y);
  void *(*layout)(void *cairo), (*text)(void *layout, const char *s, int n), (*one_line)(void *layout, int on), (*font)(void *layout, const void *font);
  void *(*font_new)(const char *s), (*font_off)(void *), (*font_size)(void *, double size);
  void (*size)(void *layout, int *w, int *h), (*show)(void *cairo, void *layout), (*unref)(void *);
  int (*baseline)(void *layout);
} P;
static int pango(void) {
  static const char *const NAME[] = { "cairo_image_surface_create", "cairo_create", "cairo_destroy", "cairo_surface_destroy", "cairo_surface_flush", "cairo_image_surface_get_data",
                                      "cairo_image_surface_get_stride", "cairo_surface_status", "cairo_move_to", "pango_cairo_create_layout", "pango_layout_set_text",
                                      "pango_layout_set_single_paragraph_mode", "pango_layout_set_font_description", "pango_font_description_from_string", "pango_font_description_free",
                                      "pango_font_description_set_absolute_size", "pango_layout_get_pixel_size", "pango_cairo_show_layout", "g_object_unref", "pango_layout_get_baseline" };
  void **const to[] = { (void **)&P.surface, (void **)&P.cairo, (void **)&P.cairo_off, (void **)&P.surface_off, (void **)&P.flush, (void **)&P.data, (void **)&P.stride, (void **)&P.bad, (void **)&P.move,
                        (void **)&P.layout, (void **)&P.text, (void **)&P.one_line, (void **)&P.font, (void **)&P.font_new, (void **)&P.font_off, (void **)&P.font_size, (void **)&P.size,
                        (void **)&P.show, (void **)&P.unref, (void **)&P.baseline };
  static int state; /* 1 here, -1 not */
  if (state) return state > 0;
  void *lib = dlopen("libpangocairo-1.0.so.0", RTLD_NOW | RTLD_LOCAL);
  state = lib ? 1 : -1;
  for (size_t i = 0; lib && i < sizeof NAME / sizeof NAME[0]; ++i) /* (what it needs itself, Cairo and GObject, is found through it) */
    if (!(*to[i] = dlsym(lib, NAME[i]))) state = -1;
  return state > 0;
}
uint8_t *anytext(const char *s, int size, int *w, int *h, int *base) {
  if (!pango()) return NULL;
  uint8_t *out = NULL;
  void *font = P.font_new("Sans Bold"), *sf = P.surface(2 /* A8 */, 1, 1), *cr = P.cairo(sf), *l = P.layout(cr);
  P.font_size(font, size * 1024.0), P.font(l, font), P.one_line(l, 1), P.text(l, s, -1), P.size(l, w, h);
  *w = (*w < ANYTEXT_WIDE ? *w : ANYTEXT_WIDE) + 2 * ANYTEXT_PAD, *base = P.baseline(l) / 1024;
  void *to = *h > 0 && *h < 16 * size ? P.surface(2, *w, *h) : NULL, *on = to ? P.cairo(to) : NULL;
  if (to && !P.bad(to) && (out = malloc((size_t)*w * *h))) {
    P.move(on, ANYTEXT_PAD, 0), P.show(on, l), P.flush(to);
    for (int y = 0; y < *h; ++y) memcpy(out + (size_t)y * *w, P.data(to) + (size_t)y * P.stride(to), (size_t)*w);
  }
  if (to) P.cairo_off(on), P.surface_off(to);
  P.unref(l), P.cairo_off(cr), P.surface_off(sf), P.font_off(font);
  return out;
}

#else
uint8_t *anytext(const char *s, int size, int *w, int *h, int *base) { return anytext_android ? anytext_android(s, size, w, h, base) : NULL; }
#endif
