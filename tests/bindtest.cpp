/*
 * Copyright (C) 2026 The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * A 2D texture and an external one on the same unit.
 */
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
#include <stdio.h>
#include <string.h>

static GLuint shader(GLenum type, const char *source)
{
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &source, NULL);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[300] = "";
        glGetShaderInfoLog(s, sizeof(log), NULL, log);
        printf("shader: %s\n", log);
    }
    return s;
}

static GLuint program(const char *fragment)
{
    GLuint p = glCreateProgram();
    glAttachShader(p, shader(GL_VERTEX_SHADER,
            "attribute vec2 a; varying vec2 b;"
            "void main() { b = a * .5 + .5; gl_Position = vec4(a, 0., 1.); }"));
    glAttachShader(p, shader(GL_FRAGMENT_SHADER, fragment));
    glBindAttribLocation(p, 0, "a");
    glLinkProgram(p);
    return p;
}

static void draw(const char *name, GLuint p)
{
    static const GLfloat v[] = { -1, -1, 3, -1, -1, 3 };
    glUseProgram(p);
    glUniform1i(glGetUniformLocation(p, "t"), 1);
    glClearColor(1, 0, 1, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glVertexAttribPointer(0, 2, GL_FLOAT, 0, 0, v);
    glEnableVertexAttribArray(0);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    GLubyte x[4] = {};
    glReadPixels(32, 32, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, x);
    GLint info = 0, size;
    GLenum type = 0;
    char uniform[20];
    glGetActiveUniform(p, 0, sizeof(uniform), NULL, &size, &type, uniform);
    glGetProgramiv(p, GL_LINK_STATUS, &info);
    printf("%-22s %d %d %d %d, sampler type %x, linked %d, error %x\n", name, x[0], x[1], x[2],
           x[3], type, info, glGetError());
}

static GLuint filled(int r, int g, int b)
{
    static GLubyte p[64 * 64][4];
    for (auto &i : p) {
        i[0] = r;
        i[1] = g;
        i[2] = b;
        i[3] = 255;
    }
    GLuint t;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, p);
    return t;
}

static void parameters(GLenum target)
{
    glTexParameteri(target, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(target, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(target, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(target, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

static void bindings(const char *when)
{
    GLint a = -1, b = -1;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &a);
    GLenum ea = glGetError();
    glGetIntegerv(GL_TEXTURE_BINDING_EXTERNAL_OES, &b);
    printf("%-22s 2D %d (error %x), external %d (error %x)\n", when, a, ea, b, glGetError());
}

int main()
{
    EGLDisplay d = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    eglInitialize(d, NULL, NULL);
    const EGLint want[] = { EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_SURFACE_TYPE,
                            EGL_PBUFFER_BIT, EGL_RED_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_NONE };
    EGLConfig c;
    EGLint n;
    eglChooseConfig(d, want, &c, 1, &n);
    const EGLint two[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
    const EGLint size[] = { EGL_WIDTH, 64, EGL_HEIGHT, 64, EGL_NONE };
    EGLContext ctx = eglCreateContext(d, c, EGL_NO_CONTEXT, two);
    EGLSurface s = eglCreatePbufferSurface(d, c, size);
    eglMakeCurrent(d, s, s, ctx);
    glViewport(0, 0, 64, 64);

    auto create = (PFNEGLCREATEIMAGEKHRPROC)eglGetProcAddress("eglCreateImageKHR");
    auto target = (PFNGLEGLIMAGETARGETTEXTURE2DOESPROC)
            eglGetProcAddress("glEGLImageTargetTexture2DOES");

    glActiveTexture(GL_TEXTURE1);
    GLuint red = filled(255, 0, 0);
    parameters(GL_TEXTURE_2D);
    GLuint green = filled(0, 255, 0);
    parameters(GL_TEXTURE_2D);
    glFinish();
    EGLImageKHR image = create(d, ctx, EGL_GL_TEXTURE_2D_KHR, (EGLClientBuffer)(size_t)red, NULL);
    GLuint external;
    glGenTextures(1, &external);
    bindings("before");
    glBindTexture(GL_TEXTURE_EXTERNAL_OES, external);
    parameters(GL_TEXTURE_EXTERNAL_OES);
    target(GL_TEXTURE_EXTERNAL_OES, image);
    printf("red %d, green %d, external %d, image %d, error %x\n", red, green, external,
           image != NULL, glGetError());
    bindings("external bound last");

    GLuint flat = program("precision mediump float; varying vec2 b; uniform sampler2D t;"
                          "void main() { gl_FragColor = texture2D(t, b); }");
    GLuint outside = program("#extension GL_OES_EGL_image_external : require\n"
                             "precision mediump float; varying vec2 b;"
                             "uniform samplerExternalOES t;"
                             "vec4 get(samplerExternalOES u) { return texture2D(u, b); }"
                             "void main() { gl_FragColor = get(t); }");
    GLuint projected = program("#extension GL_OES_EGL_image_external : require\n"
                               "precision mediump float; varying vec2 b;"
                               "uniform samplerExternalOES t;"
                               "void main() { gl_FragColor = texture2DProj(t, vec3(b, 1.)); }");
    draw("2D: green", flat);
    draw("external: red", outside);
    draw("projected: red", projected);
    glBindTexture(GL_TEXTURE_2D, green);
    bindings("2D bound last");
    draw("2D: green", flat);
    draw("external: red", outside);
    glDeleteTextures(1, &external);
    bindings("external deleted");
    draw("2D: green", flat);
    return 0;
}
