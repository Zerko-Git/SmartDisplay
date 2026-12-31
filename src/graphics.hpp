#pragma once
#include "wl/dma.h"
#include <QCoreApplication>
#include <QFile>
#include <QRectF>
#include <drm_fourcc.h>
#include <epoxy/egl.h>
#include <epoxy/gl.h>
#include <fcntl.h>
#include <gbm.h>
#include <sys/mman.h>
#include <unistd.h>

struct Graphics {
  EGLDisplay display = EGL_NO_DISPLAY;
  gbm_device *device = nullptr;
  gbm_bo *bo = nullptr;
  EGLImageKHR image = EGL_NO_IMAGE_KHR;
  wl_buffer *buffer = nullptr;
  void *data = nullptr;
  size_t length = 0;
  unsigned program = 0, input = 0, canvas = 0, current = 0, old = 0, result = 0;
  int w = 0, h = 0, bw = 0, bh = 0, pitch = 0;
  uint32_t format = 0;
  unsigned filtered = 0;
  int blur = 0, style = 0, pixelate = 0, transition = 0;
  bool dmaFailed = false;
  static GLuint shader(GLenum type, const char *code) {
    auto s = glCreateShader(type);
    glShaderSource(s, 1, &code, nullptr);
    glCompileShader(s);
    GLint valid = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &valid);
    if (!valid) {
      char log[1024] = {};
      glGetShaderInfoLog(s, sizeof(log), nullptr, log);
      qFatal("Smart Display shader: %s", log);
    }
    return s;
  }
  GLuint texture(int width, int height, bool allocate = true) {
    GLuint t = 0;
    glGenTextures(1, &t);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    if (allocate)
      glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA,
                   GL_UNSIGNED_BYTE, nullptr);
    return t;
  }
  GLint loc(const char *name) { return glGetUniformLocation(program, name); }
  void init(wl_display *wayland, int width, int height) {
    display =
        eglGetPlatformDisplayEXT(EGL_PLATFORM_WAYLAND_KHR, wayland, nullptr);
    if (!eglInitialize(display, nullptr, nullptr)) {
      display = eglGetPlatformDisplayEXT(EGL_PLATFORM_SURFACELESS_MESA, nullptr,
                                         nullptr);
      if (!eglInitialize(display, nullptr, nullptr))
        qFatal("EGL unavailable");
    }
    eglBindAPI(EGL_OPENGL_API);
    EGLint attr[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 3,
                     EGL_NONE};
    auto ctx =
        eglCreateContext(display, EGL_NO_CONFIG_KHR, EGL_NO_CONTEXT, attr);
    if (!eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, ctx) || !ctx)
      qFatal("OpenGL unavailable");
    EGLAttrib dev = 0;
    if (eglQueryDisplayAttribEXT(display, EGL_DEVICE_EXT, &dev)) {
      auto path = eglQueryDeviceStringEXT((EGLDeviceEXT)dev, 0x3377);
      if (!path)
        path =
            eglQueryDeviceStringEXT((EGLDeviceEXT)dev, EGL_DRM_DEVICE_FILE_EXT);
      if (path) {
        int fd = open(path, O_RDWR | O_CLOEXEC);
        if (fd >= 0)
          device = gbm_create_device(fd);
      }
    }
    qInfo("Smart Display renderer: %s", glGetString(GL_RENDERER));
    w = width;
    h = height;
    QFile frag(QCoreApplication::applicationDirPath() + "/../compositor.frag");
    if (!frag.open(QIODevice::ReadOnly))
      qFatal("Shader missing");
    program = glCreateProgram();
    glAttachShader(program,
                   shader(GL_VERTEX_SHADER,
                          "#version 330\nout vec2 uv;void "
                          "main(){uv=vec2((gl_VertexID<<1)&2,gl_VertexID&2);gl_"
                          "Position=vec4(2.*uv-1.,0.,1.);}"));
    glAttachShader(program,
                   shader(GL_FRAGMENT_SHADER, frag.readAll().constData()));
    glLinkProgram(program);
    glUseProgram(program);
    glUniform1i(loc("frame"), 0);
    glUniform1i(loc("previous"), 1);
    GLuint vao = 0;
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    current = texture(w, h);
    old = texture(w, h);
    result = texture(w, h);
    glGenFramebuffers(1, &canvas);
    glBindFramebuffer(GL_FRAMEBUFFER, canvas);
    glViewport(0, 0, w, h);
  }
  void reset() {
    if (buffer)
      wl_buffer_destroy(buffer);
    if (input)
      glDeleteTextures(1, &input);
    if (image)
      eglDestroyImageKHR(display, image);
    if (bo)
      gbm_bo_destroy(bo);
    if (data)
      munmap(data, length);
    buffer = nullptr;
    bo = nullptr;
    image = nullptr;
    data = nullptr;
    input = 0;
  }
  bool dma(wl_display *d, zwp_linux_dmabuf_v1 *manager, int x, int y,
           uint32_t f) {
    if (!device || !manager || dmaFailed || !f ||
        qEnvironmentVariableIsSet("SMART_SHM"))
      return false;
    bo = gbm_bo_create(device, x, y, f, GBM_BO_USE_RENDERING);
    if (!bo || gbm_bo_get_plane_count(bo) != 1)
      return false;
    int fd = gbm_bo_get_fd(bo);
    if (fd < 0)
      return false;
    int stride = gbm_bo_get_stride(bo), offset = gbm_bo_get_offset(bo, 0);
    auto mod = gbm_bo_get_modifier(bo);
    EGLint attrs[] = {EGL_WIDTH,
                      x,
                      EGL_HEIGHT,
                      y,
                      EGL_LINUX_DRM_FOURCC_EXT,
                      (int)f,
                      EGL_DMA_BUF_PLANE0_FD_EXT,
                      fd,
                      EGL_DMA_BUF_PLANE0_OFFSET_EXT,
                      offset,
                      EGL_DMA_BUF_PLANE0_PITCH_EXT,
                      stride,
                      mod == DRM_FORMAT_MOD_INVALID
                          ? EGL_NONE
                          : EGL_DMA_BUF_PLANE0_MODIFIER_LO_EXT,
                      int(mod),
                      EGL_DMA_BUF_PLANE0_MODIFIER_HI_EXT,
                      int(mod >> 32),
                      EGL_NONE};
    image = eglCreateImageKHR(display, EGL_NO_CONTEXT, EGL_LINUX_DMA_BUF_EXT,
                              nullptr, attrs);
    if (!image) {
      close(fd);
      return false;
    }
    input = texture(x, y, false);
    glEGLImageTargetTexture2DOES(GL_TEXTURE_2D, image);
    if (glGetError() != GL_NO_ERROR) {
      close(fd);
      return false;
    }
    auto params = zwp_linux_dmabuf_v1_create_params(manager);
    auto queue = wl_display_create_queue(d);
    wl_proxy_set_queue((wl_proxy *)params, queue);
    static const zwp_linux_buffer_params_v1_listener listen = {
        [](void *p, auto *, wl_buffer *b) {
          *static_cast<wl_buffer **>(p) = b;
        },
        [](void *, auto *) {}};
    zwp_linux_buffer_params_v1_add_listener(params, &listen, &buffer);
    zwp_linux_buffer_params_v1_add(params, fd, 0, offset, stride, mod >> 32,
                                   mod);
    zwp_linux_buffer_params_v1_create(params, x, y, f, 0);
    close(fd);
    wl_display_roundtrip_queue(d, queue);
    if (buffer)
      wl_proxy_set_queue((wl_proxy *)buffer, nullptr);
    zwp_linux_buffer_params_v1_destroy(params);
    wl_event_queue_destroy(queue);
    return buffer;
  }
  bool prepare(wl_display *d, wl_shm *shm, zwp_linux_dmabuf_v1 *manager, int x,
               int y, int stride, uint32_t f, uint32_t df) {
    if (x <= 0 || y <= 0 || x > 16384 || y > 16384)
      return false;
    if (buffer && bw == x && bh == y && pitch == stride &&
        format == (bo ? df : f))
      return true;
    reset();
    bw = x;
    bh = y;
    pitch = stride;
    if (dma(d, manager, x, y, df)) {
      format = df;
      qInfo("Smart Display DMA-BUF %dx%d", x, y);
      return true;
    }
    reset();
    if (!shm || stride < 4 * x || stride > 131072)
      return false;
    format = f;
    int fd = memfd_create("smart-input", MFD_CLOEXEC);
    if (fd < 0)
      return false;
    length = (size_t)stride * y;
    if (ftruncate(fd, length)) {
      close(fd);
      return false;
    }
    data = mmap(nullptr, length, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (data == MAP_FAILED) {
      data = nullptr;
      close(fd);
      return false;
    }
    auto pool = wl_shm_create_pool(shm, fd, length);
    buffer = wl_shm_pool_create_buffer(pool, 0, x, y, stride, f);
    wl_shm_pool_destroy(pool);
    close(fd);
    input = texture(x, y);
    qInfo("Smart Display SHM %dx%d", x, y);
    return buffer;
  }
  void target(unsigned out) {
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                           out, 0);
  }
  void fit(bool crop, bool inverted, int rotation, QRectF mask) {
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, input);
    if (data) {
      bool red =
          format == DRM_FORMAT_XBGR8888 || format == DRM_FORMAT_ABGR8888 ||
          format == DRM_FORMAT_XBGR2101010 || format == DRM_FORMAT_ABGR2101010;
      bool ten = format == DRM_FORMAT_XBGR2101010 ||
                 format == DRM_FORMAT_XRGB2101010 ||
                 format == DRM_FORMAT_ARGB2101010 ||
                 format == DRM_FORMAT_ABGR2101010;
      glPixelStorei(GL_UNPACK_ROW_LENGTH, pitch / 4);
      glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, bw, bh, red ? GL_RGBA : GL_BGRA,
                      ten ? GL_UNSIGNED_INT_2_10_10_10_REV : GL_UNSIGNED_BYTE,
                      data);
    }
    glUniform1i(loc("rotation"), rotation);
    double x = double(w) / (rotation ? bh : bw),
           y = double(h) / (rotation ? bw : bh),
           s = crop ? std::max(x, y) : std::min(x, y);
    margin = {std::max(0., (1.-s/x)*.5), std::max(0., (1.-s/y)*.5)};
    glUniform2f(loc("oldMargin"), oldMargin.x(), oldMargin.y());
    glUniform2f(loc("extent"), s / x, s / y);
    glUniform4f(loc("mask"), mask.left(), mask.top(), mask.right(),
                mask.bottom());
    glUniform1i(loc("inverted"), inverted);
    glUniform1i(loc("composing"), false);
    target(current);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glFlush();
  }
  QPointF margin, oldMargin;
  void compose(double t, QPointF direction) {
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, old);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, current);
    glUniform1i(loc("composing"), true);
    glUniform1i(loc("transition"), transition);
    glUniform1f(loc("elapsed"), t);
    glUniform2f(loc("travel"), direction.x(), direction.y());
    target(result);
    glDrawArrays(GL_TRIANGLES, 0, 3);
  }
  // Filter the finished frame so a monitor switch never bypasses the effects.
  void read(void *ptr) {
    if (blur || pixelate) {
      if (!filtered)
        filtered = texture(w, h);
      target(filtered);
      glActiveTexture(GL_TEXTURE0);
      glBindTexture(GL_TEXTURE_2D, result);
      if (blur) {
        glGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
      }
      glUniform1i(loc("effects"), true);
      glUniform1i(loc("style"), style);
      glUniform1f(loc("strength"), blur / 100.f);
      glUniform1f(loc("blocks"), pixelate / 100.f);
      glDrawArrays(GL_TRIANGLES, 0, 3);
      glUniform1i(loc("effects"), false);
      if (blur)
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    } else {
      target(result);
    }
    glReadPixels(0, 0, w, h, GL_BGRA, GL_UNSIGNED_BYTE, ptr);
  }
};
