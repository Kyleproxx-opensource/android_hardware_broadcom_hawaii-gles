/*
 * Copyright (C) 2026 The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * EGL for Android's windows and buffers. The driver only knows surfaces of its own; its functions
 * for them end in _Int here. A window's surface is one of those, and gets the memory of the buffer
 * that the window wants drawn next.
 */
#define LOG_TAG "GLES"
#include <pthread.h>
#include <stdlib.h>
#include <unistd.h>

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
#include <cutils/atomic.h>
#include <hardware/gralloc.h>
#include <log/log.h>
#include <sync/sync.h>
#include <system/window.h>

#include "../../gralloc/gralloc_priv.h"
extern "C" {
#include "interface/khronos/common/khrn_client.h"
#include "interface/khronos/common/khrn_int_image.h"
}
#include "gles_android.h"

#define EGL_IMAGE_WRAP_BRCM 0x9993140   /* eglext_brcm.h */

extern "C" {
EGLContext eglCreateContext_Int(EGLDisplay, EGLConfig, EGLContext, const EGLint *);
EGLBoolean eglDestroyContext_Int(EGLDisplay, EGLContext);
EGLBoolean eglMakeCurrent_Int(EGLDisplay, EGLSurface, EGLSurface, EGLContext);
EGLBoolean eglInitialize_Int(EGLDisplay, EGLint *, EGLint *);
EGLBoolean eglTerminate_Int(EGLDisplay);
EGLSurface eglCreateWindowSurface_Int(EGLDisplay, EGLConfig, EGLNativeWindowType, const EGLint *);
EGLSurface eglCreatePbufferSurface_Int(EGLDisplay, EGLConfig, const EGLint *);
EGLBoolean eglDestroySurface_Int(EGLDisplay, EGLSurface);
EGLBoolean eglQuerySurface_Int(EGLDisplay, EGLSurface, EGLint, EGLint *);
EGLBoolean eglBindTexImage_Int(EGLDisplay, EGLSurface, EGLint);
EGLBoolean eglReleaseTexImage_Int(EGLDisplay, EGLSurface, EGLint);
EGLBoolean eglSurfaceAttrib_Int(EGLDisplay, EGLSurface, EGLint, EGLint);
EGLImageKHR eglCreateImageKHR_Int(EGLDisplay, EGLContext, EGLenum, EGLClientBuffer,
                                  const EGLint *);
EGLBoolean eglDestroyImageKHR_Int(EGLDisplay, EGLImageKHR);
void glEGLImageTargetTexture2DOES_Int(GLenum, GLeglImageOES);
void glEGLImageTargetRenderbufferStorageOES_Int(GLenum, GLeglImageOES);
__eglMustCastToProperFunctionPointerType eglGetProcAddress_Int(const char *);
EGLBoolean eglDirectRenderingPointer(EGLDisplay, EGLSurface, void *);
void egl_keep_contents(EGLDisplay, EGLSurface);
}

/* --- objects behind the handles --- */

/* a buffer that we gave back, and the number of the frame in it */
struct Drawn {
    ANativeWindowBuffer *buffer;    /* referenced, so that no other one gets its address */
    unsigned frame;
};

struct Surface {
    EGLSurface inner;
    EGLDisplay dpy;
    ANativeWindow *window;          /* NULL for pbuffers */
    ANativeWindowBuffer *buffer;    /* what we draw into; NULL if the window gave none */
    volatile int32_t refs;          /* the application's, and one for each place it is current */
    bool multisample;
    unsigned frame;                 /* the one we draw */
    unsigned age;                   /* what is in the buffer is so many frames old; 0: unknown */
    Drawn drawn[4];
};

struct Context {
    EGLContext inner;
    volatile int32_t refs;
};

struct Image {
    EGLImageKHR inner;
    ANativeWindowBuffer *buffer;    /* NULL if it is not a buffer of Android's */
    Image *next;                    /* of those with a buffer */
};

struct Current {
    Context *context;
    Surface *draw, *read;
};

static pthread_key_t gKey;
static pthread_once_t gOnce = PTHREAD_ONCE_INIT;
static const private_module_t *gGralloc;
static pthread_mutex_t gImagesLock = PTHREAD_MUTEX_INITIALIZER;
static Image *gImages;

static void setUp()
{
    pthread_key_create(&gKey, free);
    const hw_module_t *module;
    if (hw_get_module(GRALLOC_HARDWARE_MODULE_ID, &module) == 0)
        gGralloc = (const private_module_t *)module;
    else
        ALOGE("no gralloc module");
}

static Current *current()
{
    pthread_once(&gOnce, setUp);
    Current *c = (Current *)pthread_getspecific(gKey);
    if (!c) {
        c = (Current *)calloc(1, sizeof(*c));
        LOG_ALWAYS_FATAL_IF(!c, "out of memory");
        pthread_setspecific(gKey, c);
    }
    return c;
}

static EGLint fail(EGLint error)
{
    CLIENT_GET_THREAD_STATE()->error = error;
    return EGL_FALSE;
}

/* --- buffers --- */

/* The GPU's copy of a buffer is in the tiles that it can both draw to and use as a texture */
static bool describe(ANativeWindowBuffer *buffer, KHRN_IMAGE_WRAP_T *wrap)
{
    pthread_once(&gOnce, setUp);
    if (!gGralloc || !buffer || !buffer->handle)
        return false;
    private_handle_t *h = (private_handle_t *)buffer->handle;
    int format;
    uint32_t width, height, stride, vstride, bytes = 4;
    gGralloc->getRgbInfo(h, &format, &width, &height, &stride, &vstride);
    memset(wrap, 0, sizeof(*wrap));
    switch (format) {
    case HAL_PIXEL_FORMAT_RGBA_8888: wrap->format = ABGR_8888_TF; break;
    case HAL_PIXEL_FORMAT_RGBX_8888: wrap->format = XBGR_8888_TF; break;
    case HAL_PIXEL_FORMAT_BGRA_8888: wrap->format = ARGB_8888_TF; break;
    case HAL_PIXEL_FORMAT_RGB_565: wrap->format = RGB_565_TF; bytes = 2; break;
    default:
        ALOGE("cannot use a buffer of format 0x%x", format);
        return false;
    }
    wrap->width = width;
    wrap->height = height;
    wrap->stride = stride * bytes;
    wrap->aux = h->rgb_virt;
    wrap->storage = (void *)h->rgb_phys;
    return true;
}

static void forget(Drawn *d)
{
    if (d->buffer)
        d->buffer->common.decRef(&d->buffer->common);
    d->buffer = NULL;
}

/* A window has a few buffers and gives them in turn, so we find the last frames in them */
static void remember(Surface *s)
{
    Drawn *place = &s->drawn[0];
    for (Drawn &d : s->drawn) {
        if (d.buffer == s->buffer) {
            place = &d;
            break;
        }
        if (d.frame < place->frame)
            place = &d;
    }
    s->buffer->common.incRef(&s->buffer->common);
    forget(place);
    place->buffer = s->buffer;
    place->frame = s->frame++;
}

static void findAge(Surface *s)
{
    s->age = 0;
    for (Drawn &d : s->drawn) {
        if (d.buffer && (d.buffer->width != s->buffer->width
                         || d.buffer->height != s->buffer->height
                         || s->frame - d.frame > 4))
            forget(&d);
        else if (d.buffer == s->buffer && !s->multisample)
            s->age = s->frame - d.frame;
    }
}

/* Gets the next buffer from the window and draws there from now on */
static bool dequeue(Surface *s)
{
    if (s->buffer)
        return true;
    int fence = -1;
    int err = s->window->dequeueBuffer(s->window, &s->buffer, &fence);
    if (err || !s->buffer) {
        ALOGW("the window has no buffer: %d", err);
        s->buffer = NULL;
        return false;
    }
    if (fence >= 0) {
        sync_wait(fence, -1);
        close(fence);
    }
    s->buffer->common.incRef(&s->buffer->common);
    KHRN_IMAGE_WRAP_T wrap;
    if (describe(s->buffer, &wrap) && eglDirectRenderingPointer(s->dpy, s->inner, &wrap)) {
        findAge(s);
        return true;
    }
    s->window->cancelBuffer(s->window, s->buffer, -1);
    s->buffer->common.decRef(&s->buffer->common);
    s->buffer = NULL;
    return false;
}

static void release(Surface *s)
{
    if (!s || android_atomic_dec(&s->refs) != 1)
        return;
    eglDestroySurface_Int(s->dpy, s->inner);
    if (s->window) {
        if (s->buffer) {
            s->window->cancelBuffer(s->window, s->buffer, -1);
            s->buffer->common.decRef(&s->buffer->common);
        }
        for (Drawn &d : s->drawn)
            forget(&d);
        s->window->common.decRef(&s->window->common);
    }
    delete s;
}

static void release(Context *c)
{
    if (c && android_atomic_dec(&c->refs) == 1)
        delete c;
}

/* --- display and contexts --- */

EGLBoolean eglInitialize(EGLDisplay dpy, EGLint *major, EGLint *minor)
{
    pthread_once(&gOnce, setUp);
    return eglInitialize_Int(dpy, major, minor);
}

EGLBoolean eglTerminate(EGLDisplay dpy)
{
    return eglTerminate_Int(dpy);
}

EGLContext eglCreateContext(EGLDisplay dpy, EGLConfig config, EGLContext share,
                            const EGLint *attribs)
{
    Context *shared = (Context *)share;
    EGLContext inner = eglCreateContext_Int(dpy, config, shared ? shared->inner : EGL_NO_CONTEXT,
                                            attribs);
    if (inner == EGL_NO_CONTEXT)
        return EGL_NO_CONTEXT;
    Context *c = new Context;
    c->inner = inner;
    c->refs = 1;
    return (EGLContext)c;
}

EGLBoolean eglDestroyContext(EGLDisplay dpy, EGLContext context)
{
    Context *c = (Context *)context;
    if (!c)
        return fail(EGL_BAD_CONTEXT);
    EGLBoolean ok = eglDestroyContext_Int(dpy, c->inner);   /* waits until it is not current */
    release(c);
    return ok;
}

EGLBoolean eglMakeCurrent(EGLDisplay dpy, EGLSurface draw, EGLSurface read, EGLContext context)
{
    Surface *d = (Surface *)draw, *r = (Surface *)read;
    Context *c = (Context *)context;
    if (!eglMakeCurrent_Int(dpy, d ? d->inner : EGL_NO_SURFACE, r ? r->inner : EGL_NO_SURFACE,
                            c ? c->inner : EGL_NO_CONTEXT))
        return EGL_FALSE;
    Current *cur = current();
    Current old = *cur;
    if (c) android_atomic_inc(&c->refs);
    if (d) android_atomic_inc(&d->refs);
    if (r) android_atomic_inc(&r->refs);
    cur->context = c;
    cur->draw = d;
    cur->read = r;
    release(old.draw);
    release(old.read);
    release(old.context);

    if ((d && d->window && !dequeue(d)) || (r && r->window && !dequeue(r)))
        return fail(EGL_BAD_NATIVE_WINDOW);
    return EGL_TRUE;
}

EGLContext eglGetCurrentContext(void)
{
    return (EGLContext)current()->context;
}

EGLSurface eglGetCurrentSurface(EGLint which)
{
    if (which != EGL_DRAW && which != EGL_READ) {
        fail(EGL_BAD_PARAMETER);
        return EGL_NO_SURFACE;
    }
    Current *c = current();
    return (EGLSurface)(which == EGL_DRAW ? c->draw : c->read);
}

/* --- surfaces --- */

static EGLSurface wrapSurface(EGLDisplay dpy, EGLSurface inner, ANativeWindow *window)
{
    if (inner == EGL_NO_SURFACE)
        return EGL_NO_SURFACE;
    Surface *s = new Surface();
    s->inner = inner;
    s->dpy = dpy;
    s->window = window;
    s->refs = 1;
    s->frame = 1;
    if (window)
        window->common.incRef(&window->common);
    return (EGLSurface)s;
}

EGLSurface eglCreateWindowSurface(EGLDisplay dpy, EGLConfig config, EGLNativeWindowType win,
                                  const EGLint *attribs)
{
    ANativeWindow *window = (ANativeWindow *)win;
    if (!window || window->common.magic != ANDROID_NATIVE_WINDOW_MAGIC) {
        fail(EGL_BAD_NATIVE_WINDOW);
        return EGL_NO_SURFACE;
    }
    int width = 0, height = 0;
    window->query(window, NATIVE_WINDOW_WIDTH, &width);
    window->query(window, NATIVE_WINDOW_HEIGHT, &height);
    /* one image is enough; else gralloc copies the CPU's over what the GPU drew */
    native_window_set_usage(window, GRALLOC_USAGE_HW_RENDER | GRALLOC_USAGE_HW_TEXTURE
                            | USAGE_SINGLE_IMAGE);
    /* it only takes the size from the window; see platform_get_dimensions() */
    Surface *s = (Surface *)wrapSurface(dpy, eglCreateWindowSurface_Int(dpy, config,
                       (EGLNativeWindowType)((height << 16) | (width & 0xffff)), attribs), window);
    EGLint samples = 0;
    if (s && eglGetConfigAttrib(dpy, config, EGL_SAMPLE_BUFFERS, &samples))
        s->multisample = samples;
    return (EGLSurface)s;
}

extern "C" void *egl_server_platform_create_pixmap_info(uint32_t)
{
    return NULL;                    /* Android has no pixmaps */
}

EGLSurface eglCreatePbufferSurface(EGLDisplay dpy, EGLConfig config, const EGLint *attribs)
{
    return wrapSurface(dpy, eglCreatePbufferSurface_Int(dpy, config, attribs), NULL);
}

EGLSurface eglCreatePixmapSurface(EGLDisplay, EGLConfig, EGLNativePixmapType, const EGLint *)
{
    fail(EGL_BAD_NATIVE_PIXMAP);    /* Android has none */
    return EGL_NO_SURFACE;
}

EGLBoolean eglDestroySurface(EGLDisplay, EGLSurface surface)
{
    if (surface == EGL_NO_SURFACE)
        return fail(EGL_BAD_SURFACE);
    release((Surface *)surface);
    return EGL_TRUE;
}

EGLBoolean eglQuerySurface(EGLDisplay dpy, EGLSurface surface, EGLint attribute, EGLint *value)
{
    Surface *s = (Surface *)surface;
    if (!s)
        return fail(EGL_BAD_SURFACE);
    if (attribute == EGL_BUFFER_AGE_EXT && value) {
        if (current()->draw != s)
            return fail(EGL_BAD_SURFACE);
        *value = s->window && s->buffer ? s->age : 0;
        if (*value)
            egl_keep_contents(dpy, s->inner);
        return EGL_TRUE;
    }
    if (s->window && !s->buffer && value) {
        /* nothing drawn yet, the window may have another size by now */
        if (attribute == EGL_WIDTH || attribute == EGL_HEIGHT) {
            s->window->query(s->window, attribute == EGL_WIDTH ? NATIVE_WINDOW_WIDTH
                             : NATIVE_WINDOW_HEIGHT, value);
            return EGL_TRUE;
        }
    }
    return eglQuerySurface_Int(dpy, s->inner, attribute, value);
}

EGLBoolean eglSurfaceAttrib(EGLDisplay dpy, EGLSurface surface, EGLint attribute, EGLint value)
{
    Surface *s = (Surface *)surface;
    return s ? eglSurfaceAttrib_Int(dpy, s->inner, attribute, value) : fail(EGL_BAD_SURFACE);
}

EGLBoolean eglSwapBuffers(EGLDisplay, EGLSurface surface)
{
    Surface *s = (Surface *)surface;
    if (!s || current()->draw != s)
        return fail(EGL_BAD_SURFACE);
    if (!s->window)
        return EGL_TRUE;
    if (!s->buffer)
        return dequeue(s) ? EGL_TRUE : fail(EGL_BAD_NATIVE_WINDOW);

    glFlush();
    /* those who read the buffer will wait for the job that glFlush() queued */
    gGralloc->rgbWritten((private_handle_t *)s->buffer->handle, gles_mm_context());
    remember(s);
    int err = s->window->queueBuffer(s->window, s->buffer, -1);
    s->buffer->common.decRef(&s->buffer->common);
    s->buffer = NULL;
    if (err || !dequeue(s))
        return fail(EGL_BAD_NATIVE_WINDOW);
    return EGL_TRUE;
}

EGLBoolean eglSwapInterval(EGLDisplay, EGLint interval)
{
    Surface *s = current()->draw;
    if (!s)
        return fail(EGL_BAD_SURFACE);
    if (s->window) {
        if (interval < s->window->minSwapInterval)
            interval = s->window->minSwapInterval;
        if (interval > s->window->maxSwapInterval)
            interval = s->window->maxSwapInterval;
        s->window->setSwapInterval(s->window, interval);
    }
    return EGL_TRUE;
}

EGLBoolean eglCopyBuffers(EGLDisplay, EGLSurface, EGLNativePixmapType)
{
    return fail(EGL_BAD_NATIVE_PIXMAP);
}

EGLBoolean eglBindTexImage(EGLDisplay dpy, EGLSurface surface, EGLint buffer)
{
    Surface *s = (Surface *)surface;
    return s ? eglBindTexImage_Int(dpy, s->inner, buffer) : fail(EGL_BAD_SURFACE);
}

EGLBoolean eglReleaseTexImage(EGLDisplay dpy, EGLSurface surface, EGLint buffer)
{
    Surface *s = (Surface *)surface;
    return s ? eglReleaseTexImage_Int(dpy, s->inner, buffer) : fail(EGL_BAD_SURFACE);
}

/* --- images --- */

EGLImageKHR eglCreateImageKHR(EGLDisplay dpy, EGLContext context, EGLenum target,
                              EGLClientBuffer source, const EGLint *attribs)
{
    Context *c = (Context *)context;
    EGLContext inner = c ? c->inner : EGL_NO_CONTEXT;
    ANativeWindowBuffer *buffer = NULL;
    KHRN_IMAGE_WRAP_T wrap;
    if (target == EGL_NATIVE_BUFFER_ANDROID) {
        buffer = (ANativeWindowBuffer *)source;
        if (!buffer || buffer->common.magic != ANDROID_NATIVE_BUFFER_MAGIC
                || !describe(buffer, &wrap)) {
            fail(EGL_BAD_PARAMETER);
            return EGL_NO_IMAGE_KHR;
        }
        target = EGL_IMAGE_WRAP_BRCM;
        source = (EGLClientBuffer)&wrap;
        inner = EGL_NO_CONTEXT;
        attribs = NULL;             /* there are none that matter, and it refuses new ones */
    }
    EGLImageKHR made = eglCreateImageKHR_Int(dpy, inner, target, source, attribs);
    if (made == EGL_NO_IMAGE_KHR)
        return EGL_NO_IMAGE_KHR;
    Image *image = new Image;
    image->inner = made;
    image->buffer = buffer;
    if (buffer) {
        buffer->common.incRef(&buffer->common);
        pthread_mutex_lock(&gImagesLock);
        image->next = gImages;
        gImages = image;
        pthread_mutex_unlock(&gImagesLock);
    }
    return (EGLImageKHR)image;
}

/* A job that draws to this memory is in the queue. If it is an image with a buffer of Android's,
 * those who read the buffer have to wait for the job, and the CPU has an image of its own. */
extern "C" void gles_image_drawn(const void *pixels)
{
    pthread_mutex_lock(&gImagesLock);
    for (Image *i = gImages; i; i = i->next) {
        private_handle_t *h = (private_handle_t *)i->buffer->handle;
        if (h->rgb_virt == pixels) {
            gGralloc->rgbWritten(h, gles_mm_context());
            break;
        }
    }
    pthread_mutex_unlock(&gImagesLock);
}

EGLBoolean eglDestroyImageKHR(EGLDisplay dpy, EGLImageKHR handle)
{
    Image *image = (Image *)handle;
    if (!image)
        return fail(EGL_BAD_PARAMETER);
    if (image->buffer) {
        /* what was drawn must reach the CPU's image as long as we know the buffer */
        if ((image->buffer->usage & GRALLOC_USAGE_SW_READ_MASK) && current()->context)
            glFlush();
        pthread_mutex_lock(&gImagesLock);
        Image **i = &gImages;
        while (*i != image)
            i = &(*i)->next;
        *i = image->next;
        pthread_mutex_unlock(&gImagesLock);
    }
    EGLBoolean ok = eglDestroyImageKHR_Int(dpy, image->inner);
    if (image->buffer)
        image->buffer->common.decRef(&image->buffer->common);
    delete image;
    return ok;
}

void glEGLImageTargetTexture2DOES(GLenum target, GLeglImageOES image)
{
    glEGLImageTargetTexture2DOES_Int(target, image ? ((Image *)image)->inner : EGL_NO_IMAGE_KHR);
}

void glEGLImageTargetRenderbufferStorageOES(GLenum target, GLeglImageOES image)
{
    glEGLImageTargetRenderbufferStorageOES_Int(target,
                                               image ? ((Image *)image)->inner : EGL_NO_IMAGE_KHR);
}

/* --- fences: the last job at that time --- */

struct Sync {
    uint64_t job;
};

EGLSyncKHR eglCreateSyncKHR(EGLDisplay, EGLenum type, const EGLint *attribs)
{
    if (type != EGL_SYNC_FENCE_KHR || (attribs && attribs[0] != EGL_NONE)) {
        fail(EGL_BAD_ATTRIBUTE);
        return EGL_NO_SYNC_KHR;
    }
    if (!current()->context) {
        fail(EGL_BAD_MATCH);
        return EGL_NO_SYNC_KHR;
    }
    glFlush();
    Sync *sync = new Sync;
    sync->job = gles_last_job();
    fail(EGL_SUCCESS);
    return (EGLSyncKHR)sync;
}

EGLBoolean eglDestroySyncKHR(EGLDisplay, EGLSyncKHR sync)
{
    if (!sync)
        return fail(EGL_BAD_PARAMETER);
    delete (Sync *)sync;
    return EGL_TRUE;
}

EGLint eglClientWaitSyncKHR(EGLDisplay, EGLSyncKHR sync, EGLint, EGLTimeKHR timeout)
{
    if (!sync)
        return fail(EGL_BAD_PARAMETER);
    int64_t ns = timeout > INT64_MAX ? -1 : (int64_t)timeout;
    return gles_wait_job(((Sync *)sync)->job, ns) ? EGL_CONDITION_SATISFIED_KHR
                                                  : EGL_TIMEOUT_EXPIRED_KHR;
}

/* the GPU does the jobs of a process in order, so it has waited already */
EGLint eglWaitSyncKHR(EGLDisplay, EGLSyncKHR sync, EGLint)
{
    return sync ? EGL_TRUE : fail(EGL_BAD_PARAMETER);
}

EGLBoolean eglSignalSyncKHR(EGLDisplay, EGLSyncKHR, EGLenum)
{
    return fail(EGL_BAD_MATCH);
}

EGLBoolean eglGetSyncAttribKHR(EGLDisplay, EGLSyncKHR sync, EGLint attribute, EGLint *value)
{
    if (!sync || !value)
        return fail(EGL_BAD_PARAMETER);
    switch (attribute) {
    case EGL_SYNC_TYPE_KHR:
        *value = EGL_SYNC_FENCE_KHR;
        return EGL_TRUE;
    case EGL_SYNC_STATUS_KHR:
        *value = gles_wait_job(((Sync *)sync)->job, 0) ? EGL_SIGNALED_KHR : EGL_UNSIGNALED_KHR;
        return EGL_TRUE;
    case EGL_SYNC_CONDITION_KHR:
        *value = EGL_SYNC_PRIOR_COMMANDS_COMPLETE_KHR;
        return EGL_TRUE;
    }
    return fail(EGL_BAD_ATTRIBUTE);
}

/* our hwcomposer asks for the buffer that was drawn */
extern "C" EGLClientBuffer eglGetRenderBufferANDROID(EGLDisplay, EGLSurface surface)
{
    Surface *s = (Surface *)surface;
    return s && s->buffer ? (EGLClientBuffer)s->buffer->handle : NULL;
}

/* The driver only knows its own versions of these, which cannot take our handles */
__eglMustCastToProperFunctionPointerType eglGetProcAddress(const char *name)
{
#define ENTRY(f) { #f, (__eglMustCastToProperFunctionPointerType)f }
    static const struct {
        const char *name;
        __eglMustCastToProperFunctionPointerType function;
    } ours[] = {
        ENTRY(eglCreateImageKHR),
        ENTRY(eglDestroyImageKHR),
        ENTRY(glEGLImageTargetTexture2DOES),
        ENTRY(glEGLImageTargetRenderbufferStorageOES),
        ENTRY(eglGetRenderBufferANDROID),
        ENTRY(eglCreateSyncKHR),
        ENTRY(eglDestroySyncKHR),
        ENTRY(eglClientWaitSyncKHR),
        ENTRY(eglWaitSyncKHR),
        ENTRY(eglSignalSyncKHR),
        ENTRY(eglGetSyncAttribKHR),
    };
#undef ENTRY
    for (size_t i = 0; name && i < sizeof(ours) / sizeof(ours[0]); i++)
        if (!strcmp(name, ours[i].name))
            return ours[i].function;
    return eglGetProcAddress_Int(name);
}
