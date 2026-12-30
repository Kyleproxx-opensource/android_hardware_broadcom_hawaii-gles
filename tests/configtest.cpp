/*
 * Copyright (C) 2026 The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */
/* Prints all configurations and what the driver says it can do. */
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <stdio.h>
#include <string.h>

int main()
{
    EGLDisplay d = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    eglInitialize(d, 0, 0);
    printf("%s\n%s\n", eglQueryString(d, EGL_VERSION), eglQueryString(d, EGL_EXTENSIONS));
    EGLConfig c[100];
    EGLint n = 0, v;
    eglGetConfigs(d, c, 100, &n);
    static const struct { const char *name; EGLint id; } as[] = {
        { "id", EGL_CONFIG_ID }, { "r", EGL_RED_SIZE }, { "g", EGL_GREEN_SIZE },
        { "b", EGL_BLUE_SIZE }, { "a", EGL_ALPHA_SIZE }, { "buf", EGL_BUFFER_SIZE },
        { "d", EGL_DEPTH_SIZE }, { "s", EGL_STENCIL_SIZE }, { "ms", EGL_SAMPLES },
        { "msb", EGL_SAMPLE_BUFFERS }, { "surf", EGL_SURFACE_TYPE },
        { "rend", EGL_RENDERABLE_TYPE }, { "conf", EGL_CONFORMANT }, { "vis", EGL_NATIVE_VISUAL_ID },
        { "vtyp", EGL_NATIVE_VISUAL_TYPE }, { "nat", EGL_NATIVE_RENDERABLE },
        { "cav", EGL_CONFIG_CAVEAT }, { "fbt", EGL_FRAMEBUFFER_TARGET_ANDROID },
        { "rec", EGL_RECORDABLE_ANDROID }, { "bRGB", EGL_BIND_TO_TEXTURE_RGB },
        { "bRGBA", EGL_BIND_TO_TEXTURE_RGBA }, { "maxi", EGL_MAX_SWAP_INTERVAL },
        { "mini", EGL_MIN_SWAP_INTERVAL }, { "lev", EGL_LEVEL }, { "maxw", EGL_MAX_PBUFFER_WIDTH },
        { "tt", EGL_TRANSPARENT_TYPE },
    };
    for (int i = 0; i < n; i++) {
        for (size_t k = 0; k < sizeof(as) / sizeof(as[0]); k++) {
            v = -9;
            if (eglGetConfigAttrib(d, c[i], as[k].id, &v))
                printf("%s=%x ", as[k].name, v);
            else
                printf("%s=! ", as[k].name);
        }
        eglGetError();
        printf("\n");
    }
    EGLint a[] = { EGL_RENDERABLE_TYPE, 4, EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_NONE };
    EGLint ca[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
    EGLint sa[] = { EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE };
    eglChooseConfig(d, a, c, 1, &n);
    EGLSurface s = eglCreatePbufferSurface(d, c[0], sa);
    eglMakeCurrent(d, s, s, eglCreateContext(d, c[0], 0, ca));
    printf("%s\n", glGetString(GL_EXTENSIONS));
    static const struct { const char *name; GLenum id; } gs[] = {
#define G(x) { #x, x }
        G(GL_MAX_TEXTURE_SIZE), G(GL_MAX_CUBE_MAP_TEXTURE_SIZE), G(GL_MAX_VERTEX_ATTRIBS),
        G(GL_MAX_VERTEX_UNIFORM_VECTORS), G(GL_MAX_VARYING_VECTORS),
        G(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS), G(GL_MAX_VERTEX_TEXTURE_IMAGE_UNITS),
        G(GL_MAX_TEXTURE_IMAGE_UNITS), G(GL_MAX_FRAGMENT_UNIFORM_VECTORS),
        G(GL_MAX_RENDERBUFFER_SIZE), G(GL_SUBPIXEL_BITS), G(GL_SAMPLES), G(GL_DEPTH_BITS),
        G(GL_STENCIL_BITS), G(GL_NUM_COMPRESSED_TEXTURE_FORMATS), G(GL_NUM_SHADER_BINARY_FORMATS),
        G(GL_IMPLEMENTATION_COLOR_READ_FORMAT), G(GL_IMPLEMENTATION_COLOR_READ_TYPE),
        G(GL_SHADER_COMPILER),
    };
    for (size_t k = 0; k < sizeof(gs) / sizeof(gs[0]); k++) {
        GLint x[8] = { -1 };
        glGetIntegerv(gs[k].id, x);
        printf("%s %x\n", gs[k].name, x[0]);
    }
    printf("error %x\n", glGetError());
    return 0;
}
