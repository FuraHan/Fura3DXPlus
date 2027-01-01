/* wpk_test.c: every model pack given opens, and damaged copies of the small ones are refused or harmless (src/render.c wpk_open).
 * cc -g -O1 -w -fsanitize=address,undefined -DWMMT_EGL -Isrc -Ithird_party/khronos test/wpk_test.c src/render.c -lz -lm \
 *    -Wl,--unresolved-symbols=ignore-all -no-pie -o /tmp/wpk_test      (no GL: only the parts that read the file run)
 * /tmp/wpk_test <a file to write the copies to> <.wpk>... */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "render.h"

int main(int argc, char **argv) {
  int bad = 0, copies = 0, refused = 0;
  if (!freopen("/dev/null", "w", stderr)) return 1;
  for (int a = 2; a < argc; ++a) {
    wpk_scene s;
    if (wpk_open(&s, argv[a]) != 0) {
      printf("does not open: %s\n", argv[a]), bad++;
      continue;
    }
    assert(wpk_progress(&s) == 0.0f); /* (a loading page's bar starts empty ... */
    s.next_tex = s.n_tex, s.next_batch = s.n_batch / 2;
    const float half = wpk_progress(&s);
    s.next_batch = s.n_batch;
    assert(half >= 0.0f && half <= wpk_progress(&s) && wpk_progress(&s) > 0.99f && wpk_progress(&s) <= 1.0f); /* ... and ends full) */
    s.next_tex = s.next_batch = 0;
    wpk_free(&s);
    FILE *f = fopen(argv[a], "rb");
    static unsigned char b[2 << 20], c[2 << 20];
    const size_t n = fread(b, 1, sizeof b, f);
    fclose(f);
    if (n == sizeof b || copies >= 3000) continue;
    for (int k = 0; k < 40; ++k, ++copies) {
      memcpy(c, b, n);
      for (int j = 0; j < 1 + k % 6; ++j) c[(size_t)rand() % (k % 4 ? 32 : k % 3 ? 4096 : n) % n] = (unsigned char)rand();
      if (k % 5 == 0) c[n - 1 - (size_t)rand() % 8] = (unsigned char)rand();
      f = fopen(argv[1], "wb"), fwrite(c, 1, k % 9 ? n : (size_t)rand() % n, f), fclose(f);
      if (wpk_open(&s, argv[1]) != 0) refused++;
      else wpk_free(&s);
    }
  }
  printf("wpk_test: %d packs, %d do not open; %d damaged copies, %d refused\n", argc - 2, bad, copies, refused);
  return bad != 0;
}
