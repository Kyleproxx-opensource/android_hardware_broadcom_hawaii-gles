/*
 * Copyright (C) 2026 The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * OpenGL ES 1.1: matrices, colours, textures, lights, fog and glDrawTexiOES.
 */
#include <EGL/egl.h>
#include <GLES/gl.h>
#include <GLES/glext.h>
#include <stdio.h>

static const GLfloat kQuad[] = { -1, -1, 1, -1, -1, 1, 1, 1 };
static const GLfloat kCoords[] = { 0, 0, 1, 0, 0, 1, 1, 1 };

static void start()
{
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glColor4f(1, 1, 1, 1);
    glClearColor(1, 0, 1, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

static void show(const char *name)
{
    static const int at[][2] = { { 8, 8 }, { 56, 8 }, { 8, 56 }, { 56, 56 }, { 32, 32 } };
    printf("%-16s", name);
    for (auto &a : at) {
        GLubyte p[4] = {};
        glReadPixels(a[0], a[1], 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
        printf(" %3d,%3d,%3d,%3d", p[0], p[1], p[2], p[3]);
    }
    printf("  error %x\n", glGetError());
}

static void quad()
{
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

int main()
{
    EGLDisplay d = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    eglInitialize(d, NULL, NULL);
    const EGLint want[] = { EGL_RENDERABLE_TYPE, EGL_OPENGL_ES_BIT, EGL_SURFACE_TYPE,
                            EGL_PBUFFER_BIT, EGL_RED_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_DEPTH_SIZE,
                            16, EGL_NONE };
    const EGLint size[] = { EGL_WIDTH, 64, EGL_HEIGHT, 64, EGL_NONE };
    EGLConfig c;
    EGLint n;
    eglChooseConfig(d, want, &c, 1, &n);
    EGLSurface s = eglCreatePbufferSurface(d, c, size);
    EGLContext ctx = eglCreateContext(d, c, EGL_NO_CONTEXT, NULL);
    eglMakeCurrent(d, s, s, ctx);
    printf("%s, error %x\n", glGetString(GL_VERSION), eglGetError());
    glViewport(0, 0, 64, 64);
    glEnableClientState(GL_VERTEX_ARRAY);
    glVertexPointer(2, GL_FLOAT, 0, kQuad);

    start();
    glColor4f(1, 0.5f, 0, 1);
    quad();
    show("colour");

    start();
    glTranslatef(0.5f, 0.5f, 0);
    glScalef(0.5f, 0.5f, 1);
    quad();
    show("matrix");

    start();
    static const GLubyte colors[] = { 255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255,
                                      255, 255, 255, 255 };
    glEnableClientState(GL_COLOR_ARRAY);
    glColorPointer(4, GL_UNSIGNED_BYTE, 0, colors);
    quad();
    glDisableClientState(GL_COLOR_ARRAY);
    show("colour array");

    static GLubyte pixels[32][32][4];
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++) {
            pixels[y][x][0] = x < 16 ? 200 : 20;
            pixels[y][x][1] = y < 16 ? 150 : 30;
            pixels[y][x][2] = 90;
            pixels[y][x][3] = 255;
        }
    GLuint t;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 32, 32, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    glTexParameterx(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameterx(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glEnable(GL_TEXTURE_2D);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glTexCoordPointer(2, GL_FLOAT, 0, kCoords);

    start();
    glTexEnvx(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    quad();
    show("replace");

    start();
    glColor4f(0.5f, 1, 0.5f, 1);
    glTexEnvx(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    quad();
    show("modulate");

    start();
    const GLint crop[] = { 0, 32, 32, -32 };
    glTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_CROP_RECT_OES, crop);
    glTexEnvx(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    glDrawTexiOES(0, 0, 0, 64, 64);
    show("glDrawTexiOES");

    start();
    glDrawTexiOES(24, 24, 0, 32, 32);
    show("smaller");

    start();
    glEnable(GL_SCISSOR_TEST);
    glScissor(0, 0, 32, 32);
    glDrawTexiOES(0, 0, 0, 64, 64);
    glDisable(GL_SCISSOR_TEST);
    show("scissor");

    start();
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(1, 1, 1, 0.5f);
    glTexEnvx(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    quad();
    glDisable(GL_BLEND);
    show("blend");
    glDisable(GL_TEXTURE_2D);

    start();
    const GLfloat position[] = { 0, 0, 1, 0 }, red[] = { 1, 0.25f, 0, 1 };
    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);
    glLightfv(GL_LIGHT0, GL_POSITION, position);
    glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE, red);
    glNormal3f(0, 0, 1);
    quad();
    glDisable(GL_LIGHTING);
    show("light");

    start();
    const GLfloat fog[] = { 0, 0, 1, 1 };
    glEnable(GL_FOG);
    glFogx(GL_FOG_MODE, GL_LINEAR);
    glFogf(GL_FOG_START, 0);
    glFogf(GL_FOG_END, 2);
    glFogfv(GL_FOG_COLOR, fog);
    glTranslatef(0, 0, -0.5f);
    quad();
    glDisable(GL_FOG);
    show("fog");

    start();
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.5f);
    glColor4f(0, 1, 0, 0.25f);
    quad();
    glDisable(GL_ALPHA_TEST);
    show("alpha test");
    return 0;
}
