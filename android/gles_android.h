/*
 * Copyright (C) 2026 The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef GLES_ANDROID_H
#define GLES_ANDROID_H

#include <stdint.h>

#ifdef __cplusplus
struct mm_context;

/* where the GPU's jobs are queued; NULL before EGL is initialised */
struct mm_context *gles_mm_context();

/* The number of the last job so far, and waiting for all jobs up to that one. A negative time is
 * for ever; false if the time was not enough. */
uint64_t gles_last_job();
bool gles_wait_job(uint64_t number, int64_t ns);

extern "C"
#endif
/* how often the kernel had to reset the GPU because a job of this process hung */
unsigned gles_resets(void);

#endif
