/*
 * Copyright (C) 2026 The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Draws to a window whose frames the CPU reads, as those of an ImageReader.
 */
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <gui/BufferQueue.h>
#include <gui/CpuConsumer.h>
#include <gui/Surface.h>
#include <stdio.h>

using namespace android;

int main()
{
    const int W = 200, H = 120;
    sp<IGraphicBufferProducer> producer;
    sp<IGraphicBufferConsumer> consumer;
    BufferQueue::createBufferQueue(&producer, &consumer);
    sp<CpuConsumer> cpu = new CpuConsumer(consumer, 1);
    cpu->setDefaultBufferSize(W, H);
    cpu->setDefaultBufferFormat(HAL_PIXEL_FORMAT_RGBA_8888);
    sp<Surface> window = new Surface(producer);

    EGLDisplay d = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    eglInitialize(d, 0, 0);
    const EGLint a[] = { EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE,
                         8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_NONE };
    const EGLint version[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
    EGLConfig c;
    EGLint n;
    eglChooseConfig(d, a, &c, 1, &n);
    EGLSurface s = eglCreateWindowSurface(d, c, window.get(), 0);
    eglMakeCurrent(d, s, s, eglCreateContext(d, c, 0, version));
    printf("surface %d, error %x\n", s != EGL_NO_SURFACE, eglGetError());

    int bad = 0;
    for (int frame = 0; frame < 20; frame++) {
        /* a colour of its own for each frame, and the upper left quarter blue */
        glClearColor(frame / 20.f, 1, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        glEnable(GL_SCISSOR_TEST);
        glScissor(0, H / 2, W / 2, H / 2);
        glClearColor(0, 0, 1, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        glDisable(GL_SCISSOR_TEST);
        eglSwapBuffers(d, s);
        CpuConsumer::LockedBuffer b;
        if (cpu->lockNextBuffer(&b)) {
            printf("frame %d: no buffer\n", frame);
            bad++;
            continue;
        }
        /* the config decides about the format */
        const int r = b.format == HAL_PIXEL_FORMAT_BGRA_8888 ? 2 : 0;
        int wrong = 0;
        for (int y = 0; y < H; y++) {
            for (int x = 0; x < W; x++) {
                const uint8_t *p = b.data + (y * b.stride + x) * 4;
                const bool blue = y < H / 2 && x < W / 2;
                const int red = blue ? 0 : frame * 255 / 20;
                if (abs(p[r] - red) > 2 || p[1] != (blue ? 0 : 255) || p[2 - r] != (blue ? 255 : 0))
                    wrong++;
            }
        }
        if (wrong)
            printf("frame %d: %d pixels are wrong\n", frame, wrong);
        bad += wrong != 0;
        cpu->unlockBuffer(b);
    }
    printf("%d of 20 frames are wrong\n", bad);
    return bad != 0;
}
