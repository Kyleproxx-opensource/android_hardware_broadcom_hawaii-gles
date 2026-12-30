/*
 * Copyright (C) 2026 The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Textures that contexts share, by themselves and as an EGLImage, and fences.
 */
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
#include <stdio.h>

static EGLDisplay gDisplay;
static EGLConfig gConfig;

static EGLContext context(EGLContext share)
{
    const EGLint a[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
    return eglCreateContext(gDisplay, gConfig, share, a);
}

static EGLSurface surface()
{
    const EGLint a[] = { EGL_WIDTH, 64, EGL_HEIGHT, 64, EGL_NONE };
    return eglCreatePbufferSurface(gDisplay, gConfig, a);
}

static GLuint shader(GLenum type, const char *source)
{
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &source, NULL);
    glCompileShader(s);
    GLint ok;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[300];
        glGetShaderInfoLog(s, sizeof(log), NULL, log);
        printf("shader: %s\n", log);
    }
    return s;
}

static void draw(const char *name, GLenum target, GLuint texture)
{
    GLuint p = glCreateProgram();
    glAttachShader(p, shader(GL_VERTEX_SHADER,
            "attribute vec2 a; varying vec2 b;"
            "void main() { b = a * .5 + .5; gl_Position = vec4(a, 0., 1.); }"));
    glAttachShader(p, shader(GL_FRAGMENT_SHADER, target == GL_TEXTURE_2D
            ? "precision mediump float; varying vec2 b; uniform sampler2D s;"
              "void main() { gl_FragColor = texture2D(s, b); }"
            : "#extension GL_OES_EGL_image_external : require\n"
              "precision mediump float; varying vec2 b; uniform samplerExternalOES s;"
              "void main() { gl_FragColor = texture2D(s, b); }"));
    glBindAttribLocation(p, 0, "a");
    glLinkProgram(p);
    glUseProgram(p);
    glViewport(0, 0, 64, 64);
    glClearColor(1, 0, 1, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(target, texture);
    static const GLfloat v[] = { -1, -1, 3, -1, -1, 3 };
    glVertexAttribPointer(0, 2, GL_FLOAT, 0, 0, v);
    glEnableVertexAttribArray(0);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    GLubyte x[4] = { 9, 9, 9, 9 };
    glReadPixels(32, 32, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, x);
    printf("%s: %d %d %d %d (want 10 200 30 255), gl error %x\n", name, x[0], x[1], x[2], x[3],
           glGetError());
}

static void parameters(GLenum target)
{
    glTexParameteri(target, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(target, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(target, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(target, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

static GLuint filled()
{
    static GLubyte p[64 * 64][4];
    for (auto &i : p) {
        i[0] = 10;
        i[1] = 200;
        i[2] = 30;
        i[3] = 255;
    }
    GLuint t;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, p);
    parameters(GL_TEXTURE_2D);
    return t;
}

int main()
{
    gDisplay = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    eglInitialize(gDisplay, NULL, NULL);
    const EGLint want[] = { EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_SURFACE_TYPE,
                            EGL_PBUFFER_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8,
                            EGL_ALPHA_SIZE, 8, EGL_NONE };
    EGLint n;
    eglChooseConfig(gDisplay, want, &gConfig, 1, &n);
    EGLContext first = context(EGL_NO_CONTEXT), other = context(EGL_NO_CONTEXT);
    EGLContext shared = context(first);
    EGLSurface s = surface(), sOther = surface(), sShared = surface();

    eglMakeCurrent(gDisplay, s, s, first);
    GLuint texture = filled();
    draw("same context", GL_TEXTURE_2D, texture);
    glFinish();

    EGLSyncKHR fence = eglCreateSyncKHR(gDisplay, EGL_SYNC_FENCE_KHR, NULL);
    printf("fence %d, error %x\n", fence != EGL_NO_SYNC_KHR, eglGetError());
    if (fence != EGL_NO_SYNC_KHR)
        printf("wait %x (want 30f6)\n",
               eglClientWaitSyncKHR(gDisplay, fence, EGL_SYNC_FLUSH_COMMANDS_BIT_KHR, 1000000000));

    const EGLint level[] = { EGL_GL_TEXTURE_LEVEL_KHR, 0, EGL_IMAGE_PRESERVED_KHR, EGL_TRUE,
                             EGL_NONE };
    EGLImageKHR image = eglCreateImageKHR(gDisplay, first, EGL_GL_TEXTURE_2D_KHR,
                                          (EGLClientBuffer)(size_t)texture, level);
    printf("texture image %d, error %x\n", image != EGL_NO_IMAGE_KHR, eglGetError());

    eglMakeCurrent(gDisplay, sShared, sShared, shared);
    draw("shared context", GL_TEXTURE_2D, texture);
    if (image == EGL_NO_IMAGE_KHR)
        return 1;

    eglMakeCurrent(gDisplay, sOther, sOther, other);
    const GLenum targets[] = { GL_TEXTURE_2D, GL_TEXTURE_EXTERNAL_OES };
    for (GLenum target : targets) {
        GLuint t;
        glGenTextures(1, &t);
        glBindTexture(target, t);
        parameters(target);
        glEGLImageTargetTexture2DOES(target, image);
        draw(target == GL_TEXTURE_2D ? "other context, 2D" : "other context, external", target, t);
    }
    return 0;
}
