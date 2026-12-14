// The same symbol lists define the typed table and populate it once.
#define WL_LIST(F) \
  F(wl_egl_window_create) F(wl_egl_window_destroy)
#define EGL_LIST(F) \
  F(eglChooseConfig) F(eglCreateContext) F(eglCreateWindowSurface) \
  F(eglDestroySurface) F(eglGetDisplay) F(eglInitialize) \
  F(eglMakeCurrent) F(eglSwapBuffers) F(eglSwapInterval)
#define GL_LIST(F) \
  F(glAttachShader) F(glBindAttribLocation) F(glBindTexture) \
  F(glBlendFunc) F(glClear) F(glCompileShader) \
  F(glCreateProgram) F(glCreateShader) F(glDeleteShader) \
  F(glDeleteTextures) F(glDisable) F(glDrawArrays) \
  F(glEnable) F(glEnableVertexAttribArray) F(glGenTextures) \
  F(glGetError) F(glGetProgramiv) F(glGetShaderiv) \
  F(glGetString) F(glGetUniformLocation) F(glLinkProgram) \
  F(glScissor) F(glShaderSource) F(glTexImage2D) F(glTexSubImage2D) \
  F(glTexParameteri) F(glUniform1f) F(glUseProgram) \
  F(glVertexAttribPointer) F(glViewport)

#define MEMBER(name) __typeof__(&name) name;
static struct {
  WL_LIST(MEMBER) EGL_LIST(MEMBER) GL_LIST(MEMBER)
} api;
#undef MEMBER
static bool load_gpu_api(void) {
  void *wl = dlopen("libwayland-egl.so.1", RTLD_NOW | RTLD_LOCAL);
  void *egl = dlopen("libEGL.so.1", RTLD_NOW | RTLD_LOCAL);
  void *es = dlopen("libGLESv2.so.2", RTLD_NOW | RTLD_LOCAL);
  if (!wl || !egl || !es)
    return false;
#define BIND(lib, name)                                                        \
  if (!(api.name = dlsym(lib, #name)))                                         \
    return false;
#define GET_WL(name) BIND(wl, name)
#define GET_EGL(name) BIND(egl, name)
#define GET_GL(name) BIND(es, name)
  WL_LIST(GET_WL)
  EGL_LIST(GET_EGL)
  GL_LIST(GET_GL)
  return true;
}
#undef BIND
#undef GET_WL
#undef GET_EGL
#undef GET_GL
#undef GL_LIST
#undef EGL_LIST
#undef WL_LIST
