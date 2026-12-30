/*
 * Copyright (C) 2026 The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */
/* Spins a triangle in a window of its own, above everything else. windowtest [frames] [format] */
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <gui/ISurfaceComposerClient.h>
#include <gui/Surface.h>
#include <gui/SurfaceComposerClient.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <utils/Timers.h>

using namespace android;

static GLuint sh(GLenum t, const char *s)
{
    GLuint h = glCreateShader(t);
    glShaderSource(h, 1, &s, 0);
    glCompileShader(h);
    return h;
}

static void read(const char *name, int x, int y)
{
    unsigned char c[4] = { 9, 9, 9, 9 };
    glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, c);
    printf("%-15s %3d %3d %3d %3d\n", name, c[0], c[1], c[2], c[3]);
}

int main(int argc, char **argv)
{
    int frames = argc > 1 ? atoi(argv[1]) : 60;
    int format = argc > 2 ? atoi(argv[2]) : PIXEL_FORMAT_RGBA_8888;
    sp<SurfaceComposerClient> client = new SurfaceComposerClient;
    sp<SurfaceControl> control = client->createSurface(String8("gles test"), 400, 300, format, 0);
    if (control == NULL || !control->isValid()) {
        printf("no window\n");
        return 1;
    }
    SurfaceComposerClient::openGlobalTransaction();
    control->setLayer(0x7fffffff);
    control->setPosition(40, 200);
    control->show();
    SurfaceComposerClient::closeGlobalTransaction();
    sp<Surface> window = control->getSurface();
    /* what Android's libEGL does, which is not between us and the driver here */
#ifndef SYSTEM_EGL
    native_window_api_connect(window.get(), NATIVE_WINDOW_API_EGL);
    native_window_set_buffers_format(window.get(), format);
#endif

    EGLDisplay d = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    eglInitialize(d, 0, 0);
    EGLint n = 0, bits = format == PIXEL_FORMAT_RGB_565 ? 5 : 8;
    EGLint a[] = { EGL_RENDERABLE_TYPE, 4, EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RED_SIZE, bits,
                   EGL_ALPHA_SIZE, format == PIXEL_FORMAT_RGBA_8888 ? 8 : 0, EGL_DEPTH_SIZE, 16,
                   EGL_NONE };
    EGLConfig c;
    eglChooseConfig(d, a, &c, 1, &n);
    EGLint ca[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
    EGLContext x = eglCreateContext(d, c, 0, ca);
    EGLSurface s = eglCreateWindowSurface(d, c, window.get(), 0);
    printf("configs %d context %p surface %p error %x\n", n, x, s, eglGetError());
    if (!eglMakeCurrent(d, s, s, x)) {
        printf("eglMakeCurrent failed: %x\n", eglGetError());
        return 1;
    }
    GLuint p = glCreateProgram();
    glAttachShader(p, sh(GL_VERTEX_SHADER, "attribute vec4 a;attribute vec3 c;varying vec3 v;"
                         "uniform vec2 r;void main(){v=c;gl_Position=vec4(a.x*r.x-a.y*r.y,"
                         "a.x*r.y+a.y*r.x,a.z,1.);}"));
    glAttachShader(p, sh(GL_FRAGMENT_SHADER, "precision mediump float;varying vec3 v;"
                         "void main(){gl_FragColor=vec4(v,1.);}"));
    glBindAttribLocation(p, 0, "a");
    glBindAttribLocation(p, 1, "c");
    glLinkProgram(p);
    glUseProgram(p);
    /* the grey one is behind the other, although it is drawn later */
    static const GLfloat v[] = { 0, .8, 0, 1, 0, 0,  -.7, -.5, 0, 0, 1, 0,  .7, -.5, 0, 0, 0, 1,
                                 -.9, .9, .5, .5, .5, .5,  -.9, -.9, .5, .5, .5, .5,
                                 .9, .9, .5, .5, .5, .5 };
    glVertexAttribPointer(0, 3, GL_FLOAT, 0, 24, v);
    glVertexAttribPointer(1, 3, GL_FLOAT, 0, 24, v + 3);
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glEnable(GL_DEPTH_TEST);
    glViewport(0, 0, 400, 300);
    nsecs_t start = systemTime();
    for (int i = 0; i < frames; i++) {
        float t = (frames - 1 - i) * 0.05f;     /* ends upright */
        glClearColor(0, .2f, .3f, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glUniform2f(glGetUniformLocation(p, "r"), cosf(t), sinf(t));
        glDrawArrays(GL_TRIANGLES, 0, 6);
        if (!eglSwapBuffers(d, s)) {
            printf("frame %d: error %x\n", i, eglGetError());
            break;
        }
    }
    if (argc > 3) {         /* one more frame, with less usual things */
        glDisable(GL_DEPTH_TEST);
        glClearColor(.2f, .4f, .6f, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        read("clear", 5, 5);
        glEnable(GL_SCISSOR_TEST);
        glScissor(0, 0, 100, 100);
        glClearColor(1, .5f, 0, .5f);
        glClear(GL_COLOR_BUFFER_BIT);
        read("part", 50, 50);
        read("kept", 150, 50);
        glScissor(100, 0, 100, 100);
        glColorMask(1, 0, 0, 0);
        glClear(GL_COLOR_BUFFER_BIT);
        read("only red", 150, 50);
        glScissor(200, 0, 200, 300);
        glColorMask(0, 1, 1, 1);
        glUniform2f(glGetUniformLocation(p, "r"), 1, 0);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        read("drawn, not red", 220, 120);
        glColorMask(1, 1, 1, 1);
        glDisable(GL_SCISSOR_TEST);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        glDrawArrays(GL_TRIANGLES, 3, 3);
        read("added", 60, 200);
        glBlendFunc(GL_DST_COLOR, GL_ZERO);
        glDrawArrays(GL_TRIANGLES, 3, 3);
        read("multiplied", 60, 200);
        glDisable(GL_BLEND);
        eglSwapBuffers(d, s);
    }
    printf("%d frames in %d ms, error %x\n", frames, (int)((systemTime() - start) / 1000000),
           glGetError());
    fflush(stdout);
    sleep(argc > 3 ? 1 : 6);
    eglMakeCurrent(d, 0, 0, 0);
    eglDestroySurface(d, s);
    eglDestroyContext(d, x);
    eglTerminate(d);
    return 0;
}
