/*
 * Copyright (C) 2026 The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Hands the driver's control lists to the kernel, through the job queue in libuip. The kernel runs
 * the jobs of all processes one after another, clears the caches of the GPU before each, and gives
 * the binner more memory when it needs it.
 *
 * Everything here but done() runs with the lock of the EGL server held.
 */
#define LOG_TAG "GLES"
#include <stdlib.h>
#include <string.h>

#include <log/log.h>
#include <utils/Condition.h>
#include <utils/Mutex.h>
#include <utils/Timers.h>

#include "../../gralloc/uip.h"
#include "interface/khronos/common/khrn_int_common.h"
#include "middleware/khronos/common/2708/khrn_prod_4.h"
#include "middleware/khronos/common/khrn_hw.h"
#include "cl_check.h"
#include "gles_android.h"

extern "C" {
void mem_register_gl_interlock(mm_context *mm);
void mem_unregister_gl_interlock();
int mm_get_version_info(mm_context *mm, void *info);
uint32_t rtos_hw_addr(const void *virt);
void *rtos_hw_unaddr(uint32_t phys);
}

#define JOB_SUCCESS 8               /* MM_JOB_STATUS_SUCCESS, there too; what is above are errors */
#define JOB_BIN_RENDER 0x66000001   /* V3D_BIN_REND_JOB in the kernel's mm_fw_usr_ifc.h */
/* The driver keeps the memory of a frame until its job is done */
#define MAX_PENDING 8

struct Job {
    uint32_t callbackData[8];   /* has to be first */
    Job *next;
    uint8_t *lists[4];          /* begin and end for the binner, then for the renderer */
    uint32_t special0, binSize;
    KHRN_HW_CALLBACK_T callback;
    uint64_t number;
    bool submitted, ok, done;
};

/* struct v3d_version_info_t in the kernel's drivers/char/broadcom/mm/v3d/v3d_bin_render.h */
struct V3dInfo {
    uint32_t technology, vpmSize, hdr, semaphores, tmus, qpus, slices, revision, tlbDouble,
             tlbSize, vriSize;
    uint32_t binAddr, binSize;  /* memory for tile lists, shared by all jobs */
};

static mm_context *gMm;
static V3dInfo gInfo;

static android::Mutex gLock;        /* for "done", the positions and gRunning */
static android::Condition gFinished;
static unsigned gResets;
static uint64_t gNumber, gRunning[MAX_PENDING + 1];     /* 0 is an empty place */
static Job *gFirst, *gLast;
static unsigned gPending;

/* how many jobs were queued and are finished; the driver compares these to see what it can touch */
uint64_t khrn_hw_enter_pos;
uint32_t khrn_hw_bin_exit_pos_0, khrn_hw_bin_exit_pos_1;
uint32_t khrn_hw_render_exit_pos_0, khrn_hw_render_exit_pos_1;

static void finishLocked(Job *job)
{
    job->done = true;
    for (uint64_t &running : gRunning)
        if (running == job->number)
            running = 0;
    gFinished.broadcast();
    khrn_hw_advance_bin_exit_pos();
    khrn_hw_advance_render_exit_pos();
}

/* on libuip's thread or in mm_sync() */
static void done(void *, uint32_t status, uint32_t id, void *)
{
    gLock.lock();
    if (status > JOB_SUCCESS) {
        ALOGE("the GPU was reset, job status %u", status);
        gResets++;
    }
    finishLocked((Job *)id);
    gLock.unlock();
}

mm_context *gles_mm_context()
{
    return gMm;
}

uint64_t gles_last_job()
{
    android::Mutex::Autolock lock(gLock);
    return gNumber;
}

unsigned gles_resets()
{
    android::Mutex::Autolock lock(gLock);
    return gResets;
}

bool gles_wait_job(uint64_t number, int64_t ns)
{
    const nsecs_t end = ns < 0 || ns > seconds(3600) ? 0 : systemTime() + ns;
    android::Mutex::Autolock lock(gLock);
    for (;;) {
        bool busy = false;
        for (uint64_t running : gRunning)
            busy = busy || (running && running <= number);
        if (!busy)
            return true;
        nsecs_t left = end ? end - systemTime() : seconds(1);
        if (left <= 0)
            return false;
        gFinished.waitRelative(gLock, left);
    }
}

bool khrn_hw_init(void)
{
    gMm = mm_open(1 /* MM_V3D */, done, NULL);
    struct { int size; void *data; } info = { sizeof(gInfo), &gInfo };
    if (!gMm || mm_get_version_info(gMm, &info) || !gInfo.binSize) {
        ALOGE("cannot open the GPU");
        mm_close(gMm);
        gMm = NULL;
        return false;
    }
    mem_register_gl_interlock(gMm);
    return true;
}

void khrn_hw_term(void)
{
    khrn_hw_wait();
    mem_unregister_gl_interlock();
    mm_close(gMm);
    gMm = NULL;
}

void *khrn_hw_queue(uint8_t *binBegin, uint8_t *binEnd, KHRN_HW_CC_FLAG_T, uint8_t *renderBegin,
                    uint8_t *renderEnd, KHRN_HW_CC_FLAG_T, uint32_t, uint32_t special0,
                    uint32_t binSize, uint32_t, uint32_t, KHRN_HW_TYPE_T,
                    KHRN_HW_CALLBACK_T callback, uint32_t dataSize)
{
    khrn_hw_cleanup();
    if (gPending >= MAX_PENDING)
        khrn_hw_wait();

    Job *job = (Job *)calloc(1, sizeof(*job));
    LOG_ALWAYS_FATAL_IF(!job || dataSize > sizeof(job->callbackData), "cannot queue a job");
    job->lists[0] = binBegin;
    job->lists[1] = binEnd;
    job->lists[2] = renderBegin;
    job->lists[3] = renderEnd;
    job->special0 = special0;
    /* the binner takes its first blocks in advance */
    job->binSize = binSize + KHRN_HW_CL_BLOCK_SIZE_MAX + 2 * KHRN_HW_BIN_MEM_GRANULARITY;
    job->callback = callback;
    if (gLast)
        gLast->next = job;
    else
        gFirst = job;
    gLast = job;
    gPending++;
    android::Mutex::Autolock lock(gLock);
    job->number = ++gNumber;
    for (uint64_t &running : gRunning) {
        if (!running) {
            running = job->number;
            break;
        }
    }
    return job->callbackData;
}

void khrn_hw_ready(bool ok, void *data)
{
    Job *job = (Job *)data;
    if (job->binSize > gInfo.binSize) {
        ALOGE("the frame needs %u bytes for tile lists", job->binSize);
        ok = false;
    }
    job->ok = ok;
    job->submitted = true;
    if (ok) {
        const uint32_t specials[4] = { job->special0, gInfo.binAddr,
                                       gInfo.binAddr + gInfo.binSize, gInfo.binSize };
        /* fills in addresses, and makes the queue wait for those who still write to them */
        job->callback(KHRN_HW_CALLBACK_REASON_FIXUP, job->callbackData, specials);
        uint32_t args[4];
        for (int i = 0; i < 4; i++)
            args[i] = khrn_hw_addr(job->lists[i]);
        __sync_synchronize();
        /* GLES_JOBS=dry shows the jobs and does not run them, GLES_JOBS=show does both */
        static const char *mode = getenv("GLES_JOBS");
        if (!cl_check(args, gInfo.binAddr, gInfo.binSize, mode != NULL) ||
                (mode && !strcmp(mode, "dry"))) {
            gLock.lock();
            finishLocked(job);
            gLock.unlock();
            return;
        }
        if (mm_write(gMm, NULL, NULL, (uint32_t)job, JOB_BIN_RENDER, sizeof(args), args) >= 0)
            return;
        ALOGE("the kernel does not take the job");
    }
    gLock.lock();
    finishLocked(job);
    gLock.unlock();
}

void khrn_hw_fixup_done(bool, void *) {}

/* Frees what finished jobs used. In order, although jobs that failed are done early. */
void khrn_hw_cleanup(void)
{
    while (gFirst) {
        Job *job = gFirst;
        gLock.lock();
        bool isDone = job->done;
        gLock.unlock();
        if (!isDone)
            break;
        gFirst = job->next;
        if (!gFirst)
            gLast = NULL;
        gPending--;
        if (job->ok) {
            job->callback(KHRN_HW_CALLBACK_REASON_BIN_FINISHED_LLAT, job->callbackData, NULL);
            job->callback(KHRN_HW_CALLBACK_REASON_BIN_FINISHED, job->callbackData, NULL);
            job->callback(KHRN_HW_CALLBACK_REASON_UNFIXUP, job->callbackData, NULL);
            job->callback(KHRN_HW_CALLBACK_REASON_RENDER_FINISHED, job->callbackData, NULL);
        } else {
            job->callback(KHRN_HW_CALLBACK_REASON_OUT_OF_MEM_LLAT, job->callbackData, NULL);
            job->callback(KHRN_HW_CALLBACK_REASON_OUT_OF_MEM, job->callbackData, NULL);
        }
        free(job);
    }
}

void khrn_hw_wait(void)
{
    if (gFirst)
        mm_sync(gMm);
    khrn_hw_cleanup();
}

/* The CPU has nothing in a queue of its own, and the display is not ours to wait for */
void khrn_hw_queue_wait_for_worker(uint64_t) {}
void khrn_hw_queue_wait_for_display(EGL_DISP_HANDLE_T, uint32_t) {}
void khrn_hw_queue_display(EGL_DISP_SLOT_HANDLE_T) {}
void khrn_hw_notify_llat(void) {}
void khrn_hw_update_perf_counters(KHRN_DRIVER_COUNTERS_T *) {}
extern "C" void khrn_hw_register_perf_counters(KHRN_DRIVER_COUNTERS_T *) {}
extern "C" void khrn_hw_unregister_perf_counters(void) {}

uint32_t khrn_hw_addr(const void *virt)
{
    return rtos_hw_addr(virt);
}

void *khrn_hw_unaddr(uint32_t phys)
{
    return rtos_hw_unaddr(phys);
}
