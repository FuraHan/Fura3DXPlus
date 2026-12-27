/* A texture painted and given its mipmaps in one frame, on Android's Vulkan layer (platform/android/vkgl.c), as a livery is: what was painted has to be in it and in its
 * smaller levels. The layer records a frame and draws it at the end; the levels were once made before that, from an image nothing had been drawn to. It needs a PC with Vulkan:
 *
 *   python3 tools/vkglsl.py table tools/vkprogs vkgl_spv.c
 *   cc -g -std=gnu99 -Iplatform/android -Ithird_party/khronos test/vkgl_test.c vkgl_spv.c -lvulkan -lpthread -lm -o vkgl_test && VKGL_VALIDATE=1 ./vkgl_test
 */
#include "../platform/android/vkgl.c"

static int bad;
static void is(const char *what, const uint8_t got[4], int r, int g, int b) {
  const int ok = abs(got[0] - r) < 3 && abs(got[1] - g) < 3 && abs(got[2] - b) < 3;
  printf("%s %s: %d %d %d\n", ok ? "ok  " : "FAIL", what, got[0], got[1], got[2]);
  bad += !ok;
}
/* level l of texture t, its first pixel: copied to a texture of its own on the GPU, that read */
static void level(GLuint t, int l, uint8_t px[4]) {
  vimg *im = tex_get(t)->im;
  GLuint one, f;
  vkgl_glGenTextures(1, &one), vkgl_glBindTexture(GL_TEXTURE_2D, one);
  vkgl_glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
  vkgl_glFinish();
  vimg *to = tex_get(one)->im;
  VkCommandBuffer c = up_cmd(cur_up());
  barrier(c, im, l, 1, 0, 1, im->rest, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL), barrier(c, to, 0, 1, 0, 1, to->rest, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
  VkImageCopy r = { { im->aspect, (uint32_t)l, 0, 1 }, { 0, 0, 0 }, { to->aspect, 0, 0, 1 }, { 0, 0, 0 }, { 1, 1, 1 } };
  vkCmdCopyImage(c, im->img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, to->img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &r);
  barrier(c, im, l, 1, 0, 1, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, im->rest), barrier(c, to, 0, 1, 0, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, to->rest);
  vkgl_glGenFramebuffers(1, &f), vkgl_glBindFramebuffer(GL_FRAMEBUFFER, f);
  vkgl_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, one, 0);
  vkgl_glReadPixels(0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
  vkgl_glBindFramebuffer(GL_FRAMEBUFFER, 0);
  vkgl_glDeleteFramebuffers(1, &f), vkgl_glDeleteTextures(1, &one);
}
static void paint(GLuint t, float r, float g, float b) {
  GLuint f;
  vkgl_glGenFramebuffers(1, &f), vkgl_glBindFramebuffer(GL_FRAMEBUFFER, f);
  vkgl_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0);
  vkgl_glClearColor(r, g, b, 1), vkgl_glClear(GL_COLOR_BUFFER_BIT);
  vkgl_glBindFramebuffer(GL_FRAMEBUFFER, 0), vkgl_glDeleteFramebuffers(1, &f);
  vkgl_glBindTexture(GL_TEXTURE_2D, t), vkgl_glGenerateMipmap(GL_TEXTURE_2D);
}
int main(void) {
  if (vkgl_create(NULL, 0) != 0 || vkgl_surface(VK_NULL_HANDLE, 64, 64) != 0) return printf("no Vulkan here\n"), 2;
  uint8_t px[4];
  for (int round = 0; round < 3; ++round) { /* (each round a new texture, the last one's memory likely) */
    const float c[3] = { round == 0, round == 1, round == 2 };
    GLuint t;
    vkgl_glGenTextures(1, &t), vkgl_glBindTexture(GL_TEXTURE_2D, t);
    vkgl_glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 256, 256, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    paint(t, c[0], c[1], c[2]);
    vkgl_present();
    for (int l = 0; l < 9; l += 4) level(t, l, px), is("painted, then its mipmaps", px, (int)c[0] * 255, (int)c[1] * 255, (int)c[2] * 255);
    paint(t, 1, 1, 0); /* (it has its levels now) */
    vkgl_present();
    for (int l = 0; l < 9; l += 4) level(t, l, px), is("painted over, its mipmaps again", px, 255, 255, 0);
    vkgl_glDeleteTextures(1, &t);
    for (int i = 0; i < 4; ++i) vkgl_present();
  }
  static uint8_t up[64 * 64 * 4];
  for (int i = 0; i < 64 * 64; ++i) memcpy(up + 4 * i, (uint8_t[4]){ 0, 128, 255, 255 }, 4);
  GLuint t;
  vkgl_glGenTextures(1, &t), vkgl_glBindTexture(GL_TEXTURE_2D, t);
  vkgl_glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, up), vkgl_glGenerateMipmap(GL_TEXTURE_2D);
  for (int l = 0; l < 7; l += 3) level(t, l, px), is("a picture's mipmaps, as before", px, 0, 128, 255);
  printf(bad ? "%d FAILED\n" : "all right\n", bad);
  return bad != 0;
}
