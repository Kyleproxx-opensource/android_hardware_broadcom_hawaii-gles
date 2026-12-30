/*
 * Copyright (C) 2026 The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * What games ask for beyond the minimum: many uniforms, depth and stencil in one renderbuffer,
 * textures in the vertex shader, and to be told when the GPU was reset. With the argument "hang" it
 * gives the GPU a frame that takes longer than the kernel allows.
 */
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <initializer_list>

static const GLfloat kQuad[] = { -1, -1, 1, -1, -1, 1, 1, 1 };
static int sFailed;

static GLuint program(const char *vs, const char *fs)
{
    const char *src[] = { vs, fs };
    GLuint p = glCreateProgram();
    GLint ok;
    char log[300] = "";
    for (int i = 0; i < 2; i++) {
        GLuint s = glCreateShader(i ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
        glShaderSource(s, 1, &src[i], NULL);
        glCompileShader(s);
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            glGetShaderInfoLog(s, sizeof(log), NULL, log);
            printf("  shader %d: %s\n", i, log);
        }
        glAttachShader(p, s);
    }
    glBindAttribLocation(p, 0, "p");
    glLinkProgram(p);
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        glGetProgramInfoLog(p, sizeof(log), NULL, log);
        printf("  link: %s\n", log);
        return 0;
    }
    glUseProgram(p);
    return p;
}

static void expect(const char *what, int x, int y, int r, int g, int b)
{
    GLubyte c[4] = {};
    glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, c);
    const GLenum err = glGetError();
    const bool ok = !err && abs(c[0] - r) < 4 && abs(c[1] - g) < 4 && abs(c[2] - b) < 4;
    printf("%-34s %3d,%3d,%3d error %x %s\n", what, c[0], c[1], c[2], err, ok ? "ok" : "WRONG");
    sFailed += !ok;
}

static void quad(GLfloat scale, GLfloat z)
{
    static GLfloat v[12];
    for (int i = 0; i < 4; i++) {
        v[3 * i] = kQuad[2 * i] * scale;
        v[3 * i + 1] = kQuad[2 * i + 1] * scale;
        v[3 * i + 2] = z;
    }
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, v);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

static void uniforms(int n)
{
    char vs[400], fs[400], what[64];
    snprintf(vs, sizeof(vs), "attribute vec4 p;uniform vec4 u[%d];uniform int i;varying vec4 c;"
             "void main(){gl_Position=p;c=u[i];}", n - 2);
    snprintf(fs, sizeof(fs), "precision mediump float;uniform vec4 f[%d];varying vec4 c;"
             "void main(){gl_FragColor=vec4(c.xy,f[%d].x+f[0].x,1.);}", n - 2, n - 3);
    GLuint p = program(vs, fs);
    snprintf(what, sizeof(what), "%d vectors in both shaders", n);
    if (!p) {
        printf("%-34s does not link\n", what);
        while (glGetError()) {}
        return;
    }
    static GLfloat data[1024][4];
    for (int i = 0; i < n; i++) {
        data[i][0] = (i & 15) / 15.f;
        data[i][1] = (i >> 4) / 15.f;
        data[i][2] = data[i][3] = 1;
    }
    glUniform4fv(glGetUniformLocation(p, "u"), n - 2, data[0]);
    for (int i = 0; i < n; i++)
        data[i][0] = i == n - 3 ? .5f : i ? 1 : .25f;
    glUniform4fv(glGetUniformLocation(p, "f"), n - 2, data[0]);
    for (int i : { 0, n / 2, n - 3 }) {
        glUniform1i(glGetUniformLocation(p, "i"), i);
        quad(1, 0);
        snprintf(what, sizeof(what), "%d vectors, number %d", n, i);
        expect(what, 32, 32, (i & 15) * 17, (i >> 4) * 17, 191);
    }
}

static void stencil(const char *name, GLenum depth, GLenum sten)
{
    GLuint fb, rb[3];
    char what[64];
    glGenFramebuffers(1, &fb);
    glGenRenderbuffers(3, rb);
    glBindFramebuffer(GL_FRAMEBUFFER, fb);
    glBindRenderbuffer(GL_RENDERBUFFER, rb[0]);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8_OES, 64, 64);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, rb[0]);
    GLint v[3];
    glBindRenderbuffer(GL_RENDERBUFFER, rb[1]);
    glRenderbufferStorage(GL_RENDERBUFFER, depth, 64, 64);
    glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_INTERNAL_FORMAT, &v[0]);
    glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_DEPTH_SIZE, &v[1]);
    glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_STENCIL_SIZE, &v[2]);
    printf("%s: format %x, %d bits of depth, %d of stencil", name, v[0], v[1], v[2]);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, rb[1]);
    if (sten) {
        glBindRenderbuffer(GL_RENDERBUFFER, rb[2]);
        glRenderbufferStorage(GL_RENDERBUFFER, sten, 64, 64);
    }
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_STENCIL_ATTACHMENT, GL_RENDERBUFFER,
                              rb[sten ? 2 : 1]);
    const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    printf(", status %x, error %x\n", status, glGetError());
    if (status == GL_FRAMEBUFFER_COMPLETE) {
        glViewport(0, 0, 64, 64);
        GLuint p = program("attribute vec4 p;void main(){gl_Position=p;}",
                           "precision mediump float;uniform vec4 c;void main(){gl_FragColor=c;}");
        const GLint c = glGetUniformLocation(p, "c");
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
        glEnable(GL_DEPTH_TEST);
        glEnable(GL_STENCIL_TEST);
        /* a red square in the middle, near, which marks the stencil */
        glStencilFunc(GL_ALWAYS, 1, 255);
        glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
        glUniform4f(c, 1, 0, 0, 1);
        quad(.5f, -.5f);
        glFinish();    /* the buffers have to survive the end of a frame */
        /* green behind it: hidden by depth */
        glStencilFunc(GL_ALWAYS, 0, 255);
        glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
        glUniform4f(c, 0, 1, 0, 1);
        quad(1, 0);
        snprintf(what, sizeof(what), "%s, depth", name);
        expect(what, 32, 32, 255, 0, 0);
        expect(what, 4, 4, 0, 255, 0);
        /* blue in front of everything, only where the stencil is set */
        glStencilFunc(GL_EQUAL, 1, 255);
        glUniform4f(c, 0, 0, 1, 1);
        quad(1, -.9f);
        snprintf(what, sizeof(what), "%s, stencil", name);
        expect(what, 32, 32, 0, 0, 255);
        expect(what, 4, 4, 0, 255, 0);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_STENCIL_TEST);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &fb);
    glDeleteRenderbuffers(3, rb);
}

/* every level one colour: red, green, blue, white for sizes 8, 4, 2, 1 */
static const GLubyte kColours[][4] = { { 255, 0, 0, 255 }, { 0, 255, 0, 255 }, { 0, 0, 255, 255 },
                                       { 255, 255, 255, 255 } };

static GLuint texture(int unit, GLenum target, GLenum image, int size, int levels, int colour)
{
    static GLuint name;
    if (image == GL_TEXTURE_2D || image == GL_TEXTURE_CUBE_MAP_POSITIVE_X)
        glGenTextures(1, &name);
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(target, name);
    for (int l = 0; l < levels; l++) {
        GLubyte px[64][4];
        for (auto &p : px)
            memcpy(p, kColours[(l + colour) & 3], 4);
        glTexImage2D(image, l, GL_RGBA, size >> l, size >> l, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    }
    glTexParameteri(target, GL_TEXTURE_MIN_FILTER,
                    levels > 1 ? GL_NEAREST_MIPMAP_NEAREST : GL_NEAREST);
    glTexParameteri(target, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(target, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(target, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return name;
}

static void vertexTexture()
{
    static const char *plain = "precision mediump float;varying vec4 c;void main(){gl_FragColor=c;}";
    GLuint p;
    char what[64];
    if (!(p = program("attribute vec4 p;uniform sampler2D t;varying vec4 c;"
                      "void main(){gl_Position=p;c=texture2D(t,vec2(.75,.25));}", plain))) {
        printf("%-34s does not link\n", "texture in the vertex shader");
        while (glGetError()) {}
        return;
    }
    const GLubyte pixels[] = { 255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 0, 255 };
    texture(0, GL_TEXTURE_2D, GL_TEXTURE_2D, 1, 1, 0);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 2, 2, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    quad(1, 0);
    expect("vertex texture", 32, 32, 0, 255, 0);

    texture(0, GL_TEXTURE_2D, GL_TEXTURE_2D, 8, 4, 0);
    p = program("attribute vec4 p;uniform sampler2D t;uniform float l;varying vec4 c;"
                "void main(){gl_Position=p;c=texture2DLod(t,vec2(.5),l);}", plain);
    for (int l = 0; p && l < 4; l++) {
        glUniform1f(glGetUniformLocation(p, "l"), l);
        quad(1, 0);
        snprintf(what, sizeof(what), "vertex texture, level %d", l);
        expect(what, 32, 32, kColours[l][0], kColours[l][1], kColours[l][2]);
    }

    for (int f = 0; f < 6; f++)
        texture(0, GL_TEXTURE_CUBE_MAP, GL_TEXTURE_CUBE_MAP_POSITIVE_X + f, 4, 3, f);
    p = program("attribute vec4 p;uniform samplerCube t;uniform vec4 d;varying vec4 c;"
                "void main(){gl_Position=p;c=textureCubeLod(t,d.xyz,d.w);}", plain);
    for (int f = 0; p && f < 6; f++) {
        const int l = f % 3;
        const GLfloat s = f & 1 ? -3 : 3;
        glUniform4f(glGetUniformLocation(p, "d"), f / 2 == 0 ? s : .5f, f / 2 == 1 ? s : .5f,
                    f / 2 == 2 ? s : .5f, l);
        quad(1, 0);
        snprintf(what, sizeof(what), "vertex cube map, face %d level %d", f, l);
        const GLubyte *c = kColours[(f + l) & 3];
        expect(what, 32, 32, c[0], c[1], c[2]);
    }

    /* four textures: one in each shader only, one in both, and another in the vertex shader */
    for (int i = 0; i < 4; i++)
        texture(i, GL_TEXTURE_2D, GL_TEXTURE_2D, 4, 1, i);
    p = program("attribute vec4 p;uniform sampler2D a,both,b;varying vec4 c;"
                "void main(){gl_Position=p;vec2 m=vec2(.5);c=vec4(texture2D(a,m).r*.25,"
                "texture2D(both,m).g*.25,texture2D(b,m).b*.25,1.);}",
                "precision mediump float;uniform sampler2D f,both;varying vec4 c;void main(){"
                "vec2 m=vec2(.5);gl_FragColor=c+vec4(texture2D(f,m).rgb*.5+texture2D(both,m).rgb*.25,"
                "0.);}");
    if (p) {
        static const char *const names[] = { "a", "both", "b", "f" };
        for (int i = 0; i < 4; i++)
            glUniform1i(glGetUniformLocation(p, names[i]), i);
        quad(1, 0);
        expect("textures in both shaders", 32, 32, 191, 255, 191);
        glUniform1i(glGetUniformLocation(p, "f"), 0);
        glUniform1i(glGetUniformLocation(p, "a"), 3);
        quad(1, 0);
        expect("textures in both shaders, swapped", 32, 32, 191, 128, 64);
    }

    /* the texture tells where to draw, and the GPU has only just drawn it */
    GLuint fb, t;
    glGenFramebuffers(1, &fb);
    t = texture(0, GL_TEXTURE_2D, GL_TEXTURE_2D, 8, 1, 0);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    p = program("attribute vec4 p;uniform sampler2D t;void main(){"
                "gl_Position=vec4(p.xy*.5+texture2D(t,vec2(.5)).rg*2.-1.,0.,1.);}",
                "void main(){gl_FragColor=vec4(1.);}");
    for (int i = 0; p && i < 8; i++) {
        const int x = i & 1, y = i >> 1 & 1;
        glBindTexture(GL_TEXTURE_2D, 0);
        glBindFramebuffer(GL_FRAMEBUFFER, fb);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0);
        glClearColor(x, y, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glBindTexture(GL_TEXTURE_2D, t);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        quad(1, 0);
        snprintf(what, sizeof(what), "moved by a new texture, %d", i);
        expect(what, x ? 56 : 8, y ? 56 : 8, 255, 255, 255);
        expect(what, x ? 8 : 56, y ? 56 : 8, 0, 0, 0);
    }
    program("attribute vec4 p;uniform sampler2D t[9];varying vec4 c;void main(){gl_Position=p;"
            "vec2 m=vec2(.5);c=texture2D(t[0],m)+texture2D(t[1],m)+texture2D(t[2],m)"
            "+texture2D(t[3],m)+texture2D(t[4],m)+texture2D(t[5],m)+texture2D(t[6],m)"
            "+texture2D(t[7],m)+texture2D(t[8],m);}", plain);
    printf("(nine textures should not link)\n");
    while (glGetError()) {}
}

static void check(const char *what, bool ok)
{
    printf("%-50s %s\n", what, ok ? "ok" : "WRONG");
    sFailed += !ok;
}

typedef GLenum (*ResetStatus)();
typedef void (*ReadnPixels)(GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, GLsizei, void *);
typedef void (*GetnUniformfv)(GLuint, GLint, GLsizei, GLfloat *);

static void robustness(EGLDisplay d, EGLConfig c, EGLSurface s, bool hang)
{
    const EGLint attribs[] = { EGL_CONTEXT_CLIENT_VERSION, 2,
                               0x30bf /* ROBUST_ACCESS */, EGL_TRUE,
                               0x3138 /* RESET_NOTIFICATION_STRATEGY */, 0x31bf /* LOSE */,
                               EGL_NONE };
    EGLContext old = eglGetCurrentContext(), ctx = eglCreateContext(d, c, EGL_NO_CONTEXT, attribs);
    if (!ctx) {
        printf("no context that reports resets, error %x\n", eglGetError());
        return;
    }
    check("not shared with a context that does not report",
          !eglCreateContext(d, c, old, attribs) && eglGetError() == EGL_BAD_MATCH);
    eglMakeCurrent(d, s, s, ctx);
    ResetStatus status = (ResetStatus)eglGetProcAddress("glGetGraphicsResetStatusEXT");
    ReadnPixels read = (ReadnPixels)eglGetProcAddress("glReadnPixelsEXT");
    GetnUniformfv get = (GetnUniformfv)eglGetProcAddress("glGetnUniformfvEXT");
    GLint v = 0;
    glGetIntegerv(0x8256 /* RESET_NOTIFICATION_STRATEGY */, &v);
    check("strategy", v == 0x8252 && !glGetError());
    check("no reset", status() == GL_NO_ERROR);

    GLuint p = program("attribute vec4 p;void main(){gl_Position=p;}",
                       "precision mediump float;uniform vec4 c;void main(){gl_FragColor=c;}");
    const GLint loc = glGetUniformLocation(p, "c");
    glUniform4f(loc, 1, .5f, 0, 1);
    GLfloat u[5] = { 9, 9, 9, 9, 9 };
    get(p, loc, 15, u);
    check("uniform, too little room", glGetError() == GL_INVALID_OPERATION && u[0] == 9);
    get(p, loc, 16, u);
    check("uniform", !glGetError() && u[0] == 1 && u[1] == .5f && u[3] == 1 && u[4] == 9);
    quad(1, 0);
    GLubyte px[64] = {};
    read(0, 0, 3, 3, GL_RGBA, GL_UNSIGNED_BYTE, 35, px);
    check("pixels, too little room", glGetError() == GL_INVALID_OPERATION && !px[0]);
    read(0, 0, 3, 3, GL_RGBA, GL_UNSIGNED_BYTE, 36, px);
    check("pixels", !glGetError() && px[0] == 255 && px[35] == 255 && !px[36]);

    GLuint b[2];
    const GLubyte index[] = { 0, 1, 2, 3 };
    glGenBuffers(2, b);
    glBindBuffer(GL_ARRAY_BUFFER, b[0]);
    glBufferData(GL_ARRAY_BUFFER, sizeof(kQuad), kQuad, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, 0);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    check("all vertices of a buffer", !glGetError());
    glDrawArrays(GL_TRIANGLE_STRIP, 1, 4);
    check("one vertex too many", glGetError());
    glDrawArrays(GL_TRIANGLES, 3, 0x7ffffffe);
    check("far too many vertices", glGetError());
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, b[1]);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(index), index, GL_STATIC_DRAW);
    glDrawElements(GL_TRIANGLES, 0x7ffffffe, GL_UNSIGNED_SHORT, (void *)4);
    check("far too many indices", glGetError());
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    if (hang) {
        GLuint fb, t;
        glGenFramebuffers(1, &fb);
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 2048, 2048, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glBindFramebuffer(GL_FRAMEBUFFER, fb);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0);
        glViewport(0, 0, 2048, 2048);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        program("attribute vec4 p;varying vec4 c;void main(){gl_Position=p;c=p;}",
                "precision mediump float;varying vec4 c;void main(){vec4 v=c;"
                "for(int i=0;i<20;i++)v=sin(v*3.)+c;gl_FragColor=v;}");
        for (int i = 0; i < 100; i++)
            quad(1, 0);
        glFinish();
        const GLenum first = status();
        printf("after a frame that takes too long: status %x, then %x\n", first, status());
        check("the reset is reported once", first == 0x8255);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glDisable(GL_BLEND);
        glViewport(0, 0, 64, 64);
        program("attribute vec4 p;void main(){gl_Position=p;}",
                "void main(){gl_FragColor=vec4(0.,1.,0.,1.);}");
        quad(1, 0);
        expect("drawing afterwards", 32, 32, 0, 255, 0);
    }
    eglMakeCurrent(d, s, s, old);
}

/* changes a buffer 40 times in one frame, which is more often than the driver has copies */
static void busyBuffer(const char *how, void (*change)(const GLfloat *strip, GLsizei size))
{
    GLuint b;
    char missing[41] = "";
    program("attribute vec4 p;void main(){gl_Position=p;}",
            "void main(){gl_FragColor=vec4(0.,1.,0.,1.);}");
    glViewport(0, 0, 64, 64);
    glClearColor(1, 0, 0, 1);
    glGenBuffers(1, &b);
    glBindBuffer(GL_ARRAY_BUFFER, b);
    glBufferData(GL_ARRAY_BUFFER, sizeof(kQuad), kQuad, GL_DYNAMIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, 0);
    glEnableVertexAttribArray(0);
    glClear(GL_COLOR_BUFFER_BIT);
    for (int i = 0; i < 40; i++) {
        const float x = i / 32.f - 1;
        const GLfloat strip[] = { x, -1, x + 1 / 32.f, -1, x, 1, x + 1 / 32.f, 1 };
        change(strip, sizeof(strip));
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
    GLubyte px[64][4];
    glReadPixels(0, 32, 64, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
    bool ok = !glGetError();
    for (int i = 0; i < 64; i++) {
        const bool green = px[i][1] == 255 && !px[i][0];
        ok &= green == (i < 40);
        if (i < 40)
            missing[i] = green ? '.' : 'X';
    }
    char what[80];
    snprintf(what, sizeof(what), "40 changes, %s", how);
    check(what, ok);
    if (!ok)
        printf("  %s\n", missing);
    glDeleteBuffers(1, &b);
}

/* the same with a texture: each strip is drawn with the colour the texture had at that time */
static void busyTexture(const char *how, bool sub)
{
    GLuint t;
    program("attribute vec4 p;void main(){gl_Position=p;}",
            "precision mediump float;uniform sampler2D t;"
            "void main(){gl_FragColor=texture2D(t,vec2(.5));}");
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glClearColor(1, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_SCISSOR_TEST);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, kQuad);
    glEnableVertexAttribArray(0);
    for (int i = 0; i < 40; i++) {
        GLubyte c[16][4];
        for (auto &p : c) {
            p[0] = 0;
            p[1] = i * 6;
            p[2] = p[3] = 255;
        }
        if (sub && i)
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 4, 4, GL_RGBA, GL_UNSIGNED_BYTE, c);
        else
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 4, 4, 0, GL_RGBA, GL_UNSIGNED_BYTE, c);
        glScissor(i, 0, 1, 64);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
    glDisable(GL_SCISSOR_TEST);
    GLubyte px[64][4];
    glReadPixels(0, 32, 64, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
    bool ok = !glGetError();
    char missing[41] = "";
    for (int i = 0; i < 40; i++) {
        const bool good = px[i][1] == i * 6 && px[i][2] == 255;
        ok &= good;
        missing[i] = good ? '.' : 'X';
    }
    char what[80];
    snprintf(what, sizeof(what), "40 changes, %s", how);
    check(what, ok);
    if (!ok)
        printf("  %s\n", missing);
    glDeleteTextures(1, &t);
}

/* GL_OES_mapbuffer: what is written shows, the rest stays, also while the GPU uses the buffer */
static void mapBuffer()
{
    auto map = (PFNGLMAPBUFFEROESPROC)eglGetProcAddress("glMapBufferOES");
    auto unmap = (PFNGLUNMAPBUFFEROESPROC)eglGetProcAddress("glUnmapBufferOES");
    auto pointer = (PFNGLGETBUFFERPOINTERVOESPROC)eglGetProcAddress("glGetBufferPointervOES");
    if (!strstr((const char *)glGetString(GL_EXTENSIONS), "GL_OES_mapbuffer")) {
        printf("no GL_OES_mapbuffer\n");
        return;
    }
    GLuint b;
    GLint v = -1;
    void *q = &b;
    program("attribute vec4 p;void main(){gl_Position=p;}",
            "void main(){gl_FragColor=vec4(0.,1.,0.,1.);}");
    glViewport(0, 0, 64, 64);
    glClearColor(1, 0, 0, 1);
    glGenBuffers(1, &b);
    while (glGetError()) { }
    check("map without a buffer", !map(GL_ARRAY_BUFFER, GL_WRITE_ONLY_OES) &&
          glGetError() == GL_INVALID_OPERATION);
    glBindBuffer(GL_ARRAY_BUFFER, b);
    glBufferData(GL_ARRAY_BUFFER, sizeof(kQuad), kQuad, GL_DYNAMIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, 0);
    glEnableVertexAttribArray(0);
    check("map to read", !map(GL_ARRAY_BUFFER, GL_ARRAY_BUFFER) && glGetError() == GL_INVALID_ENUM);
    check("unmap before map", !unmap(GL_ARRAY_BUFFER) && glGetError() == GL_INVALID_OPERATION);
    GLfloat *m = (GLfloat *)map(GL_ARRAY_BUFFER, GL_WRITE_ONLY_OES);
    pointer(GL_ARRAY_BUFFER, GL_BUFFER_MAP_POINTER_OES, &q);
    glGetBufferParameteriv(GL_ARRAY_BUFFER, GL_BUFFER_MAPPED_OES, &v);
    check("map", m && q == m && v == 1 && !glGetError());
    check("map twice", !map(GL_ARRAY_BUFFER, GL_WRITE_ONLY_OES) &&
          glGetError() == GL_INVALID_OPERATION);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    check("draw while mapped", glGetError() == GL_INVALID_OPERATION);
    glBufferSubData(GL_ARRAY_BUFFER, 0, 4, kQuad);
    check("change while mapped", glGetError() == GL_INVALID_OPERATION);
    check("unmap", unmap(GL_ARRAY_BUFFER) && !glGetError());
    glClear(GL_COLOR_BUFFER_BIT);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    expect("nothing written, nothing changed", 32, 32, 0, 255, 0);

    map(GL_ARRAY_BUFFER, GL_WRITE_ONLY_OES);
    glBufferData(GL_ARRAY_BUFFER, sizeof(kQuad), kQuad, GL_DYNAMIC_DRAW);
    glGetBufferParameteriv(GL_ARRAY_BUFFER, GL_BUFFER_MAPPED_OES, &v);
    check("new contents unmap", v == 0 && !glGetError());
    map(GL_ARRAY_BUFFER, GL_WRITE_ONLY_OES);
    glDeleteBuffers(1, &b);
    check("delete while mapped", !glGetError());
}

int main(int argc, char **argv)
{
    EGLDisplay d = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    eglInitialize(d, NULL, NULL);
    const EGLint want[] = { EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_SURFACE_TYPE,
                            EGL_PBUFFER_BIT, EGL_RED_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_NONE };
    const EGLint size[] = { EGL_WIDTH, 64, EGL_HEIGHT, 64, EGL_NONE };
    const EGLint version[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
    EGLConfig c;
    EGLint n;
    eglChooseConfig(d, want, &c, 1, &n);
    EGLSurface s = eglCreatePbufferSurface(d, c, size);
    EGLContext ctx = eglCreateContext(d, c, EGL_NO_CONTEXT, version);
    eglMakeCurrent(d, s, s, ctx);
    setvbuf(stdout, NULL, _IONBF, 0);
    printf("%s, error %x\n%s\n", glGetString(GL_VERSION), eglGetError(), glGetString(GL_EXTENSIONS));
    static const struct { const char *name; GLenum id; } limits[] = {
        { "vertex uniform vectors", GL_MAX_VERTEX_UNIFORM_VECTORS },
        { "fragment uniform vectors", GL_MAX_FRAGMENT_UNIFORM_VECTORS },
        { "varying vectors", GL_MAX_VARYING_VECTORS },
        { "vertex attributes", GL_MAX_VERTEX_ATTRIBS },
        { "vertex textures", GL_MAX_VERTEX_TEXTURE_IMAGE_UNITS },
        { "fragment textures", GL_MAX_TEXTURE_IMAGE_UNITS },
        { "combined textures", GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS },
        { "texture size", GL_MAX_TEXTURE_SIZE },
        { "cube map size", GL_MAX_CUBE_MAP_TEXTURE_SIZE },
        { "renderbuffer size", GL_MAX_RENDERBUFFER_SIZE },
        { "subpixel bits", GL_SUBPIXEL_BITS },
    };
    for (auto &l : limits) {
        GLint v = -1;
        glGetIntegerv(l.id, &v);
        printf("  %-26s %d\n", l.name, v);
    }
    uniforms(128);
    uniforms(256);
    uniforms(400);
    stencil("depth24_stencil8", GL_DEPTH24_STENCIL8_OES, 0);
    stencil("depth24 + stencil8", GL_DEPTH_COMPONENT24_OES, GL_STENCIL_INDEX8);
    stencil("depth16 + stencil8", GL_DEPTH_COMPONENT16, GL_STENCIL_INDEX8);
    vertexTexture();
    busyBuffer("glBufferSubData", [](const GLfloat *strip, GLsizei size) {
        glBufferSubData(GL_ARRAY_BUFFER, 0, size, strip);
    });
    busyBuffer("glBufferData", [](const GLfloat *strip, GLsizei size) {
        glBufferData(GL_ARRAY_BUFFER, size, strip, GL_DYNAMIC_DRAW);
    });
    if (strstr((const char *)glGetString(GL_EXTENSIONS), "GL_OES_mapbuffer"))
        busyBuffer("glMapBufferOES", [](const GLfloat *strip, GLsizei size) {
            auto map = (PFNGLMAPBUFFEROESPROC)eglGetProcAddress("glMapBufferOES");
            auto unmap = (PFNGLUNMAPBUFFEROESPROC)eglGetProcAddress("glUnmapBufferOES");
            memcpy(map(GL_ARRAY_BUFFER, GL_WRITE_ONLY_OES), strip, size);
            unmap(GL_ARRAY_BUFFER);
        });
    busyTexture("glTexImage2D", false);
    busyTexture("glTexSubImage2D", true);
    mapBuffer();
    robustness(d, c, s, argc > 1 && !strcmp(argv[1], "hang"));
    printf("%d wrong\n", sFailed);
    return sFailed != 0;
}
