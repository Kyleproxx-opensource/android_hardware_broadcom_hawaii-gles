/*
 * Copyright (C) 2026 The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Frame times of what games do: a full screen drawn several times over, some work for the CPU, and
 * data that changes in each frame. gles_speedtest [layers] [ms of CPU work] [frames]
 */
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <gui/ISurfaceComposerClient.h>
#include <gui/Surface.h>
#include <gui/SurfaceComposerClient.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <utils/Timers.h>

#include <algorithm>
#include <vector>

using namespace android;

static const int kWidth = 480, kHeight = 800;

static double now()
{
    return systemTime(SYSTEM_TIME_MONOTONIC) / 1e6;
}

static GLuint shader(GLenum type, const char *source)
{
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &source, 0);
    glCompileShader(s);
    return s;
}

enum Change { NOTHING, SUB_DATA, DATA, TEXTURE };

static void run(const char *name, Change change, int size, int layers, double work, int frames,
                EGLDisplay d, EGLSurface s, int textureSize = 512)
{
    GLuint b, t;
    std::vector<char> data(std::max(size, 1024 * 1024 * 4), 0x55);
    std::vector<double> times;
    static const GLfloat quad[] = { -1, -1, 1, -1, -1, 1, 1, 1 };
    double changing = 0, swapping = 0;

    glGenBuffers(1, &b);
    glBindBuffer(GL_ARRAY_BUFFER, b);
    glBufferData(GL_ARRAY_BUFFER, std::max(size, (int)sizeof(quad)), NULL, GL_DYNAMIC_DRAW);
    memcpy(&data[0], quad, sizeof(quad));
    glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof(quad), quad);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, 0);
    glEnableVertexAttribArray(0);
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, textureSize, textureSize, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                 &data[0]);

    for (int f = -10; f < frames; f++) {
        const double start = now();
        if (change == SUB_DATA)
            glBufferSubData(GL_ARRAY_BUFFER, 0, size, &data[0]);
        else if (change == DATA)
            glBufferData(GL_ARRAY_BUFFER, size, &data[0], GL_DYNAMIC_DRAW);
        else if (change == TEXTURE)
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, size, size, GL_RGBA, GL_UNSIGNED_BYTE,
                            &data[sizeof(quad)]);
        const double changed = now();
        glClear(GL_COLOR_BUFFER_BIT);
        for (int i = 0; i < layers; i++)
            glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        while (now() - changed < work) { }
        const double drawn = now();
        eglSwapBuffers(d, s);
        const double end = now();
        if (f >= 0) {
            times.push_back(end - start);
            changing += changed - start;
            swapping += end - drawn;
        }
    }
    double sum = 0;
    for (double x : times)
        sum += x;
    std::sort(times.begin(), times.end());
    printf("%-34s %5.1f fps, frame %5.1f ms (90%% %5.1f), change %5.1f, swap %5.1f, error %x\n",
           name, 1000 * frames / sum, sum / frames, times[frames * 9 / 10], changing / frames,
           swapping / frames, glGetError());
    glDeleteBuffers(1, &b);
    glDeleteTextures(1, &t);
}

int main(int argc, char **argv)
{
    const int layers = argc > 1 ? atoi(argv[1]) : 6;
    const double work = argc > 2 ? atof(argv[2]) : 8;
    const int frames = argc > 3 ? atoi(argv[3]) : 150;
    sp<SurfaceComposerClient> client = new SurfaceComposerClient;
    sp<SurfaceControl> control = client->createSurface(String8("gles speed"), kWidth, kHeight,
                                                       PIXEL_FORMAT_RGBX_8888, 0);
    if (control == NULL || !control->isValid()) {
        printf("no window\n");
        return 1;
    }
    SurfaceComposerClient::openGlobalTransaction();
    control->setLayer(0x7fffffff);
    control->show();
    SurfaceComposerClient::closeGlobalTransaction();
    sp<Surface> window = control->getSurface();

    EGLDisplay d = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    eglInitialize(d, 0, 0);
    const EGLint want[] = { EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_SURFACE_TYPE,
                            EGL_WINDOW_BIT, EGL_RED_SIZE, 8, EGL_DEPTH_SIZE, 16, EGL_NONE };
    const EGLint version[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
    EGLConfig c;
    EGLint n;
    eglChooseConfig(d, want, &c, 1, &n);
    EGLSurface s = eglCreateWindowSurface(d, c, window.get(), 0);
    EGLContext ctx = eglCreateContext(d, c, 0, version);
    if (!eglMakeCurrent(d, s, s, ctx)) {
        printf("no context, error %x\n", eglGetError());
        return 1;
    }
    GLuint p = glCreateProgram();
    glAttachShader(p, shader(GL_VERTEX_SHADER, "attribute vec4 p;varying vec2 c;"
                                               "void main(){gl_Position=p;c=p.xy*.5+.5;}"));
    glAttachShader(p, shader(GL_FRAGMENT_SHADER, "precision mediump float;varying vec2 c;"
        "uniform sampler2D t;void main(){gl_FragColor=texture2D(t,c)*vec4(c,.5,.3);}"));
    glBindAttribLocation(p, 0, "p");
    glLinkProgram(p);
    glUseProgram(p);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glViewport(0, 0, kWidth, kHeight);

    printf("%d layers, %.0f ms of CPU work\n", layers, work);
    run("nothing changes", NOTHING, 0, layers, work, frames, d, s);
    run("glBufferSubData, 4 KB", SUB_DATA, 4096, layers, work, frames, d, s);
    run("glBufferSubData, 256 KB", SUB_DATA, 256 * 1024, layers, work, frames, d, s);
    run("glBufferData, 256 KB", DATA, 256 * 1024, layers, work, frames, d, s);
    run("glTexSubImage2D, 64x64 of 256x256", TEXTURE, 64, layers, work, frames, d, s, 256);
    run("glTexSubImage2D, 64x64 of 512x512", TEXTURE, 64, layers, work, frames, d, s);
    run("glTexSubImage2D, 512x512", TEXTURE, 512, layers, work, frames, d, s);
    return 0;
}
