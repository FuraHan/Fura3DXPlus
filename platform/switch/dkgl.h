/* dkgl: Nintendo Switch native deko3d (Maxwell GPU) shim for Fura3DXPlus's GLES2 subset (-DWMMT_DK).
 *
 * Uses DkDeviceFlags_OriginLowerLeft | DkDeviceFlags_DepthMinusOneToOne so OpenGL's clip-space
 * depth [-1, 1], bottom-left framebuffer origin, and front-face winding work identically to GLES2
 * without Y-flip hacks or shader remaps. All 51 engine shader programs are precompiled ahead of
 * time via tools/vkglsl.py dksh + uam into dkgl_dksh.c (~100 KB total). */
#ifndef WMMT_DKGL_H
#define WMMT_DKGL_H

#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
#include <stdint.h>

typedef struct {
  const char *refl; /* "key size inputmask name:code:offset ..." (vkglsl.py refl_text) */
  const uint8_t *vs;
  int n_vs;
  const uint8_t *fs;
  int n_fs;
} dkgl_prog_bin;

extern const dkgl_prog_bin DKGL_PROGS[];
extern const int DKGL_N_PROGS;

int dkgl_create(int w, int h);
void dkgl_set_lean_barriers(int on); /* A/B test: batched upload + narrow copy barriers (docs/dev/OPTIMIZATION.md R1, R2) */
void dkgl_resize(int w, int h);
void dkgl_present(void);
void dkgl_wait_idle(void);
void dkgl_destroy(void);
GLuint dkgl_program(const char *vs, const char *fs, const char **attribs, int n_attribs);
void (*dkgl_get_proc(const char *name))(void);

#define DKGL_FN(ret, name, args) ret dkgl_##name args;
#define DKGL_FUNCS                                                                                              \
  DKGL_FN(void, glActiveTexture, (GLenum))                                                                       \
  DKGL_FN(void, glBindBuffer, (GLenum, GLuint))                                                                  \
  DKGL_FN(void, glBindFramebuffer, (GLenum, GLuint))                                                             \
  DKGL_FN(void, glBindRenderbuffer, (GLenum, GLuint))                                                            \
  DKGL_FN(void, glBindTexture, (GLenum, GLuint))                                                                 \
  DKGL_FN(void, glBlendEquation, (GLenum))                                                                       \
  DKGL_FN(void, glBlendFunc, (GLenum, GLenum))                                                                   \
  DKGL_FN(void, glBufferData, (GLenum, GLsizeiptr, const void *, GLenum))                                        \
  DKGL_FN(void, glBufferSubData, (GLenum, GLintptr, GLsizeiptr, const void *))                                   \
  DKGL_FN(GLenum, glCheckFramebufferStatus, (GLenum))                                                            \
  DKGL_FN(void, glClear, (GLbitfield))                                                                           \
  DKGL_FN(void, glClearColor, (GLfloat, GLfloat, GLfloat, GLfloat))                                              \
  DKGL_FN(void, glColorMask, (GLboolean, GLboolean, GLboolean, GLboolean))                                       \
  DKGL_FN(void, glCompressedTexImage2D, (GLenum, GLint, GLenum, GLsizei, GLsizei, GLint, GLsizei, const void *)) \
  DKGL_FN(void, glCopyTexSubImage2D, (GLenum, GLint, GLint, GLint, GLint, GLint, GLsizei, GLsizei))              \
  DKGL_FN(void, glCullFace, (GLenum))                                                                            \
  DKGL_FN(void, glDeleteBuffers, (GLsizei, const GLuint *))                                                      \
  DKGL_FN(void, glDeleteFramebuffers, (GLsizei, const GLuint *))                                                 \
  DKGL_FN(void, glDeleteProgram, (GLuint))                                                                       \
  DKGL_FN(void, glDeleteRenderbuffers, (GLsizei, const GLuint *))                                                \
  DKGL_FN(void, glDeleteTextures, (GLsizei, const GLuint *))                                                     \
  DKGL_FN(void, glDepthFunc, (GLenum))                                                                           \
  DKGL_FN(void, glDepthMask, (GLboolean))                                                                        \
  DKGL_FN(void, glDisable, (GLenum))                                                                             \
  DKGL_FN(void, glDisableVertexAttribArray, (GLuint))                                                            \
  DKGL_FN(void, glDiscardFramebufferEXT, (GLenum, GLsizei, const GLenum *))                                      \
  DKGL_FN(void, glDrawArrays, (GLenum, GLint, GLsizei))                                                          \
  DKGL_FN(void, glDrawElements, (GLenum, GLsizei, GLenum, const void *))                                         \
  DKGL_FN(void, glEnable, (GLenum))                                                                              \
  DKGL_FN(void, glEnableVertexAttribArray, (GLuint))                                                             \
  DKGL_FN(void, glFinish, (void))                                                                                \
  DKGL_FN(void, glFlush, (void))                                                                                 \
  DKGL_FN(void, glFramebufferRenderbuffer, (GLenum, GLenum, GLenum, GLuint))                                     \
  DKGL_FN(void, glFramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint))                                 \
  DKGL_FN(void, glFrontFace, (GLenum))                                                                           \
  DKGL_FN(void, glGenBuffers, (GLsizei, GLuint *))                                                               \
  DKGL_FN(void, glGenFramebuffers, (GLsizei, GLuint *))                                                          \
  DKGL_FN(void, glGenRenderbuffers, (GLsizei, GLuint *))                                                         \
  DKGL_FN(void, glGenTextures, (GLsizei, GLuint *))                                                              \
  DKGL_FN(void, glGenerateMipmap, (GLenum))                                                                      \
  DKGL_FN(void, glGetBooleanv, (GLenum, GLboolean *))                                                            \
  DKGL_FN(GLenum, glGetError, (void))                                                                            \
  DKGL_FN(void, glGetFloatv, (GLenum, GLfloat *))                                                                \
  DKGL_FN(void, glGetIntegerv, (GLenum, GLint *))                                                                \
  DKGL_FN(GLboolean, glIsEnabled, (GLenum))                                                                      \
  DKGL_FN(const GLubyte *, glGetString, (GLenum))                                                                \
  DKGL_FN(GLint, glGetUniformLocation, (GLuint, const GLchar *))                                                 \
  DKGL_FN(void, glPixelStorei, (GLenum, GLint))                                                                  \
  DKGL_FN(void, glReadPixels, (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *))                          \
  DKGL_FN(void, glRenderbufferStorage, (GLenum, GLenum, GLsizei, GLsizei))                                       \
  DKGL_FN(void, glScissor, (GLint, GLint, GLsizei, GLsizei))                                                     \
  DKGL_FN(void, glStencilFunc, (GLenum, GLint, GLuint))                                                          \
  DKGL_FN(void, glStencilMask, (GLuint))                                                                         \
  DKGL_FN(void, glStencilOp, (GLenum, GLenum, GLenum))                                                           \
  DKGL_FN(void, glTexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *))     \
  DKGL_FN(void, glTexSubImage2D, (GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void *))  \
  DKGL_FN(void, glTexParameterf, (GLenum, GLenum, GLfloat))                                                      \
  DKGL_FN(void, glTexParameteri, (GLenum, GLenum, GLint))                                                        \
  DKGL_FN(void, glUniform1f, (GLint, GLfloat))                                                                   \
  DKGL_FN(void, glUniform1i, (GLint, GLint))                                                                     \
  DKGL_FN(void, glUniform2f, (GLint, GLfloat, GLfloat))                                                          \
  DKGL_FN(void, glUniform3f, (GLint, GLfloat, GLfloat, GLfloat))                                                 \
  DKGL_FN(void, glUniform3fv, (GLint, GLsizei, const GLfloat *))                                                 \
  DKGL_FN(void, glUniform4f, (GLint, GLfloat, GLfloat, GLfloat, GLfloat))                                        \
  DKGL_FN(void, glUniform4fv, (GLint, GLsizei, const GLfloat *))                                                 \
  DKGL_FN(void, glUniformMatrix4fv, (GLint, GLsizei, GLboolean, const GLfloat *))                                \
  DKGL_FN(void, glUseProgram, (GLuint))                                                                          \
  DKGL_FN(void, glVertexAttrib4f, (GLuint, GLfloat, GLfloat, GLfloat, GLfloat))                                  \
  DKGL_FN(void, glVertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void *))                \
  DKGL_FN(void, glViewport, (GLint, GLint, GLsizei, GLsizei))                                                    \
  DKGL_FN(void, glGenVertexArraysOES, (GLsizei, GLuint *))                                                       \
  DKGL_FN(void, glBindVertexArrayOES, (GLuint))                                                                  \
  DKGL_FN(void, glDeleteVertexArraysOES, (GLsizei, const GLuint *))                                              \
  DKGL_FN(void, glBlitFramebuffer, (GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum)) \
  DKGL_FN(void, glRenderbufferStorageMultisample, (GLenum, GLsizei, GLenum, GLsizei, GLsizei))                   \
  DKGL_FN(void, glInvalidateFramebuffer, (GLenum, GLsizei, const GLenum *))

DKGL_FUNCS
#undef DKGL_FN

#define glActiveTexture dkgl_glActiveTexture
#define glBindBuffer dkgl_glBindBuffer
#define glBindFramebuffer dkgl_glBindFramebuffer
#define glBindRenderbuffer dkgl_glBindRenderbuffer
#define glBindTexture dkgl_glBindTexture
#define glBlendEquation dkgl_glBlendEquation
#define glBlendFunc dkgl_glBlendFunc
#define glBufferData dkgl_glBufferData
#define glBufferSubData dkgl_glBufferSubData
#define glCheckFramebufferStatus dkgl_glCheckFramebufferStatus
#define glClear dkgl_glClear
#define glClearColor dkgl_glClearColor
#define glColorMask dkgl_glColorMask
#define glCompressedTexImage2D dkgl_glCompressedTexImage2D
#define glCopyTexSubImage2D dkgl_glCopyTexSubImage2D
#define glCullFace dkgl_glCullFace
#define glDeleteBuffers dkgl_glDeleteBuffers
#define glDeleteFramebuffers dkgl_glDeleteFramebuffers
#define glDeleteProgram dkgl_glDeleteProgram
#define glDeleteRenderbuffers dkgl_glDeleteRenderbuffers
#define glDeleteTextures dkgl_glDeleteTextures
#define glDepthFunc dkgl_glDepthFunc
#define glDepthMask dkgl_glDepthMask
#define glDisable dkgl_glDisable
#define glDisableVertexAttribArray dkgl_glDisableVertexAttribArray
#define glDiscardFramebufferEXT dkgl_glDiscardFramebufferEXT
#define glDrawArrays dkgl_glDrawArrays
#define glDrawElements dkgl_glDrawElements
#define glEnable dkgl_glEnable
#define glEnableVertexAttribArray dkgl_glEnableVertexAttribArray
#define glFinish dkgl_glFinish
#define glFlush dkgl_glFlush
#define glFramebufferRenderbuffer dkgl_glFramebufferRenderbuffer
#define glFramebufferTexture2D dkgl_glFramebufferTexture2D
#define glFrontFace dkgl_glFrontFace
#define glGenBuffers dkgl_glGenBuffers
#define glGenFramebuffers dkgl_glGenFramebuffers
#define glGenRenderbuffers dkgl_glGenRenderbuffers
#define glGenTextures dkgl_glGenTextures
#define glGenerateMipmap dkgl_glGenerateMipmap
#define glGetBooleanv dkgl_glGetBooleanv
#define glGetError dkgl_glGetError
#define glGetFloatv dkgl_glGetFloatv
#define glGetIntegerv dkgl_glGetIntegerv
#define glIsEnabled dkgl_glIsEnabled
#define glGetString dkgl_glGetString
#define glGetUniformLocation dkgl_glGetUniformLocation
#define glPixelStorei dkgl_glPixelStorei
#define glReadPixels dkgl_glReadPixels
#define glRenderbufferStorage dkgl_glRenderbufferStorage
#define glScissor dkgl_glScissor
#define glStencilFunc dkgl_glStencilFunc
#define glStencilMask dkgl_glStencilMask
#define glStencilOp dkgl_glStencilOp
#define glTexImage2D dkgl_glTexImage2D
#define glTexSubImage2D dkgl_glTexSubImage2D
#define glTexParameterf dkgl_glTexParameterf
#define glTexParameteri dkgl_glTexParameteri
#define glUniform1f dkgl_glUniform1f
#define glUniform1i dkgl_glUniform1i
#define glUniform2f dkgl_glUniform2f
#define glUniform3f dkgl_glUniform3f
#define glUniform3fv dkgl_glUniform3fv
#define glUniform4f dkgl_glUniform4f
#define glUniform4fv dkgl_glUniform4fv
#define glUniformMatrix4fv dkgl_glUniformMatrix4fv
#define glUseProgram dkgl_glUseProgram
#define glVertexAttrib4f dkgl_glVertexAttrib4f
#define glVertexAttribPointer dkgl_glVertexAttribPointer
#define glViewport dkgl_glViewport
#define glGenVertexArraysOES dkgl_glGenVertexArraysOES
#define glBindVertexArrayOES dkgl_glBindVertexArrayOES
#define glDeleteVertexArraysOES dkgl_glDeleteVertexArraysOES
#define glBlitFramebuffer dkgl_glBlitFramebuffer
#define glRenderbufferStorageMultisample dkgl_glRenderbufferStorageMultisample
#define glInvalidateFramebuffer dkgl_glInvalidateFramebuffer

#define eglGetProcAddress(n) dkgl_get_proc(n)

#endif
