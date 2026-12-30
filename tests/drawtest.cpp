/*
 * Copyright (C) 2026 The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */
/* Draws simple things off-screen and prints a few pixels of each. */
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static GLuint sh(GLenum t, const char *s)
{
    GLuint h = glCreateShader(t);
    glShaderSource(h, 1, &s, 0);
    glCompileShader(h);
    return h;
}

static GLuint program(const char *vs, const char *fs)
{
    GLuint p = glCreateProgram();
    glAttachShader(p, sh(GL_VERTEX_SHADER, vs));
    glAttachShader(p, sh(GL_FRAGMENT_SHADER, fs));
    glBindAttribLocation(p, 0, "a");
    glLinkProgram(p);
    GLint ok;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char l[300] = "";
        glGetProgramInfoLog(p, 300, 0, l);
        printf("link: %s\n", l);
    }
    glUseProgram(p);
    return p;
}

static void show(const char *name)
{
    static unsigned char x[64 * 64 * 4];
    memset(x, 9, sizeof(x));
    glReadPixels(0, 0, 64, 64, GL_RGBA, GL_UNSIGNED_BYTE, x);
    int drawn = 0;
    for (int i = 0; i < 64 * 64; i++)
        drawn += x[i * 4] != 255 || x[i * 4 + 1] != 0 || x[i * 4 + 2] != 255;
    unsigned char *a = x + (16 * 64 + 16) * 4, *b = x + (48 * 64 + 40) * 4;
    printf("%-22s %4d pixels, (16,16) %d %d %d %d, (40,48) %d %d %d %d, error %x\n", name, drawn,
           a[0], a[1], a[2], a[3], b[0], b[1], b[2], b[3], glGetError());
    for (int y = 60; getenv("MAP") && y >= 0; y -= 4) {
        for (int i = 0; i < 64; i += 2) {
            unsigned char *q = x + (y * 64 + i) * 4;
            putchar(q[0] == 255 && !q[1] && q[2] == 255 ? '.' : '#');
        }
        putchar('\n');
    }
}

int main(int argc, char **argv)
{
    int only = argc > 1 ? atoi(argv[1]) : -1;
    EGLDisplay d = eglGetDisplay(0);
    eglInitialize(d, 0, 0);
    EGLint n, a[] = { EGL_RENDERABLE_TYPE, 4, EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RED_SIZE, 8,
                      EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_NONE };
    EGLConfig c;
    /* FORMAT=5 is BGRA, 1 is RGBA */
    EGLConfig all[40];
    eglChooseConfig(d, a, all, 40, &n);
    c = all[0];
    for (int i = 0; i < n && getenv("FORMAT"); i++) {
        EGLint visual;
        eglGetConfigAttrib(d, all[i], EGL_NATIVE_VISUAL_ID, &visual);
        if (visual == atoi(getenv("FORMAT"))) {
            c = all[i];
            break;
        }
    }
    EGLint ca[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
    EGLint sa[] = { EGL_WIDTH, 64, EGL_HEIGHT, 64, EGL_NONE };
    EGLContext x = eglCreateContext(d, c, 0, ca);
    EGLSurface s = eglCreatePbufferSurface(d, c, sa);
    eglMakeCurrent(d, s, s, x);
    printf("%s, %s\n", glGetString(GL_RENDERER), glGetString(GL_VERSION));

    static const char *plain = "attribute vec4 a;void main(){gl_Position=a;gl_PointSize=20.;}";
    static const char *vary = "attribute vec4 a;varying vec4 v;void main(){gl_Position=a;v=a;}";
    static const char *red = "precision mediump float;void main(){gl_FragColor=vec4(1.,.5,0.,1.);}";
    static const char *mix = "precision mediump float;varying vec4 v;"
                             "void main(){gl_FragColor=vec4(v.xy*.5+.5,0.,1.);}";
    static const GLfloat tri[] = { -1, -1, 0, 1,  3, -1, 0, 1,  -1, 3, 0, 1 };
    static const GLfloat small[] = { -.5, -.5, 0, 1,  .5, -.5, 0, 1,  -.5, .5, 0, 1 };
    static const GLfloat mid[] = { 0, 0, 0, 1 };
    static const GLushort idx[] = { 0, 1, 2 };
    glViewport(0, 0, 64, 64);
    glClearColor(1, 0, 1, 1);
    glEnableVertexAttribArray(0);
    for (int i = 0; i < 6; i++) {
        if (only >= 0 && i != only)
            continue;
        static const char *names[] = { "plain", "small", "point", "indexed", "varying", "scissor" };
        program(i == 4 ? vary : plain, i == 4 ? mix : red);
        glClear(GL_COLOR_BUFFER_BIT);
        glVertexAttribPointer(0, 4, GL_FLOAT, 0, 0, i == 1 ? small : i == 2 ? mid : tri);
        if (i == 5) {
            glEnable(GL_SCISSOR_TEST);
            glScissor(8, 8, 16, 16);
        }
        if (i == 3)
            glDrawElements(GL_TRIANGLES, 3, GL_UNSIGNED_SHORT, idx);
        else
            glDrawArrays(i == 2 ? GL_POINTS : GL_TRIANGLES, 0, i == 2 ? 1 : 3);
        glDisable(GL_SCISSOR_TEST);
        show(names[i]);
    }

    /* one colour: as Android's user interface does it, with it and with a picture's alpha */
    static const char *uni = "precision mediump float;uniform vec4 c;void main(){gl_FragColor=c;}";
    static const char *mul = "precision mediump float;uniform vec4 c;varying vec4 v;"
                             "void main(){gl_FragColor=c*v.w;}";
    static const GLfloat colours[][4] = { { .1f, .2f, .3f, 1 }, { 0, 0, 0, 0 }, { 1, 1, 1, 1 },
                                          { 0, 0, 0, .5f }, { .2f, 0, 0, 1 } };
    for (int i = 0; i < 20; i++) {
        const GLfloat *k = colours[i % 5];
        GLuint p = program(i < 10 ? plain : vary, i < 10 ? uni : mul);
        glUniform4fv(glGetUniformLocation(p, "c"), 1, k);
        glClearColor(1, 0, 1, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        if (i / 5 % 2) {
            glEnable(GL_BLEND);
            glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        }
        glVertexAttribPointer(0, 4, GL_FLOAT, 0, 0, tri);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glDisable(GL_BLEND);
        char name[40];
        snprintf(name, 40, "%s%s %g %g %g %g", i < 10 ? "u" : "u*v", i / 5 % 2 ? " blend" : "",
                 k[0], k[1], k[2], k[3]);
        show(name);
    }
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    show("cleared to 0");
    return 0;
}
