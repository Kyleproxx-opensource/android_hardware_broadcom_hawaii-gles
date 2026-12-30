/*
 * Copyright (C) 2026 The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once
#include <system/window.h>
#ifdef __cplusplus
typedef struct ANativeWindowBuffer android_native_buffer_t;
#else
typedef ANativeWindowBuffer_t android_native_buffer_t;
#endif
typedef struct ANativeWindow android_native_window_t;
