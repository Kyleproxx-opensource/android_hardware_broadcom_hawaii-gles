/*
 * Copyright (C) 2026 The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */
/*
 * Android buffers as textures and to draw into: which way up they are, and their colours.
 * The first number of each line is the format.
 */
#define EGL_EGLEXT_PROTOTYPES
#define GL_GLEXT_PROTOTYPES
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
#include <stdio.h>
#include <string.h>
#include <ui/GraphicBuffer.h>

using namespace android;

static const int W = 128, H = 128;
static EGLDisplay d;

static GLuint program(bool external)
{
    const char *vs = "attribute vec2 p; varying vec2 t;"
                     "void main() { t = p * .5 + .5; gl_Position = vec4(p, 0, 1); }";
    const char *fs[2] = {
        "precision mediump float; varying vec2 t; uniform sampler2D s;"
        "void main() { gl_FragColor = texture2D(s, t); }",
        "#extension GL_OES_EGL_image_external : require\n"
        "precision mediump float; varying vec2 t; uniform samplerExternalOES s;"
        "void main() { gl_FragColor = texture2D(s, t); }" };
    GLuint v = glCreateShader(GL_VERTEX_SHADER), f = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(v, 1, &vs, 0);
    glCompileShader(v);
    glShaderSource(f, 1, &fs[external], 0);
    glCompileShader(f);
    GLuint p = glCreateProgram();
    glAttachShader(p, v);
    glAttachShader(p, f);
    glBindAttribLocation(p, 0, "p");
    glLinkProgram(p);
    return p;
}

static void quad()
{
    static const GLfloat q[] = { -1, -1, 1, -1, -1, 1, 1, 1 };
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, q);
    glEnableVertexAttribArray(0);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

static void show(const char *what, const unsigned char *lo, const unsigned char *hi)
{
    printf("  %-34s start %3d %3d %3d %3d, end %3d %3d %3d %3d, error %x/%x\n", what,
           lo[0], lo[1], lo[2], lo[3], hi[0], hi[1], hi[2], hi[3], glGetError(), eglGetError());
}

static void readBack(const char *what)
{
    unsigned char lo[4], hi[4];
    glReadPixels(W / 2, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, lo);
    glReadPixels(W / 2, H - 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, hi);
    show(what, lo, hi);
}

static void sample(const char *what, EGLImageKHR image, GLenum target, GLuint prog)
{
    GLuint t;
    glGenTextures(1, &t);
    glBindTexture(target, t);
    glTexParameteri(target, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(target, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glEGLImageTargetTexture2DOES(target, image);
    glUseProgram(prog);
    glViewport(0, 0, W, H);
    glClear(GL_COLOR_BUFFER_BIT);
    quad();
    readBack(what);
    glDeleteTextures(1, &t);
}

static void cpu(const char *what, const sp<GraphicBuffer> &b)
{
    unsigned char *m, out[2][4];
    glFinish();
    b->lock(GRALLOC_USAGE_SW_READ_OFTEN, (void **)&m);
    int bytes = b->getPixelFormat() == HAL_PIXEL_FORMAT_RGB_565 ? 2 : 4;
    for (int i = 0; i < 2; i++) {
        memset(out[i], 0, 4);
        memcpy(out[i], m + ((i ? H - 8 : 8) * b->getStride() + W / 2) * bytes, bytes);
    }
    b->unlock();
    show(what, out[0], out[1]);
}

int main()
{
    d = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    eglInitialize(d, 0, 0);
    EGLint a[] = { EGL_RENDERABLE_TYPE, 4, EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RED_SIZE, 8,
                   EGL_ALPHA_SIZE, 8, EGL_NONE };
    EGLint ca[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
    EGLint sa[] = { EGL_WIDTH, W, EGL_HEIGHT, H, EGL_NONE };
    EGLConfig c;
    EGLint n;
    eglChooseConfig(d, a, &c, 1, &n);
    EGLSurface s = eglCreatePbufferSurface(d, c, sa);
    eglMakeCurrent(d, s, s, eglCreateContext(d, c, 0, ca));
    GLuint plain = program(false), ext = program(true);

    static const int formats[] = { HAL_PIXEL_FORMAT_RGBA_8888, HAL_PIXEL_FORMAT_RGBX_8888,
                                   HAL_PIXEL_FORMAT_BGRA_8888, HAL_PIXEL_FORMAT_RGB_565 };
    for (int f : formats) {
        printf("format %d; first rows 250 100 0, last rows 0 200 40 in memory order\n", f);
        sp<GraphicBuffer> b = new GraphicBuffer(W, H, f, GRALLOC_USAGE_SW_WRITE_OFTEN
                | GRALLOC_USAGE_SW_READ_OFTEN | GRALLOC_USAGE_HW_TEXTURE);
        unsigned char *m;
        b->lock(GRALLOC_USAGE_SW_WRITE_OFTEN, (void **)&m);
        for (int y = 0; y < H; y++) {
            for (int x = 0; x < W; x++) {
                if (f == HAL_PIXEL_FORMAT_RGB_565) {
                    unsigned short v = y < H / 2 ? 0xfb20 : 0x0645;
                    memcpy(m + (y * b->getStride() + x) * 2, &v, 2);
                } else {
                    unsigned char v[4] = { 250, 100, 0, 255 };
                    if (y >= H / 2)
                        v[0] = 0, v[1] = 200, v[2] = 40;
                    memcpy(m + (y * b->getStride() + x) * 4, v, 4);
                }
            }
        }
        b->unlock();
        EGLImageKHR i = eglCreateImageKHR(d, EGL_NO_CONTEXT, EGL_NATIVE_BUFFER_ANDROID,
                                          (EGLClientBuffer)b->getNativeBuffer(), 0);
        if (!i) {
            printf("  no image, error %x\n", eglGetError());
            continue;
        }
        sample("as 2D texture (t=0, t=1)", i, GL_TEXTURE_2D, plain);
        sample("as external texture (t=0, t=1)", i, GL_TEXTURE_EXTERNAL_OES, ext);
        eglDestroyImageKHR(d, i);

        /* drawing to it: red below, green above */
        b = new GraphicBuffer(W, H, f, GRALLOC_USAGE_SW_READ_OFTEN | GRALLOC_USAGE_HW_TEXTURE
                              | GRALLOC_USAGE_HW_RENDER);
        i = eglCreateImageKHR(d, EGL_NO_CONTEXT, EGL_NATIVE_BUFFER_ANDROID,
                              (EGLClientBuffer)b->getNativeBuffer(), 0);
        GLuint t, fb;
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        glEGLImageTargetTexture2DOES(GL_TEXTURE_2D, i);
        glGenFramebuffers(1, &fb);
        glBindFramebuffer(GL_FRAMEBUFFER, fb);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0);
        printf("  frame buffer %x\n", glCheckFramebufferStatus(GL_FRAMEBUFFER));
        glClearColor(1, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        glEnable(GL_SCISSOR_TEST);
        glScissor(0, H / 2, W, H / 2);
        glClearColor(0, 1, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        glDisable(GL_SCISSOR_TEST);
        readBack("red below, green above, read (y=0)");
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glClearColor(0, 0, 0, 1);
        sample("the same as texture (t=0, t=1)", i, GL_TEXTURE_2D, plain);
        cpu("the same in memory", b);
        glDeleteFramebuffers(1, &fb);
        glDeleteTextures(1, &t);
        eglDestroyImageKHR(d, i);
    }
    return 0;
}
