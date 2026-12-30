/*
 * Copyright (C) 2026 The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef TILE_COPY_H
#define TILE_COPY_H

#include "interface/khronos/common/khrn_client_platform.h"
#include "interface/khronos/common/khrn_int_image.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Copies part of an image to another one; false if it does not know the formats. The arguments are
 * those of khrn_image_wrap_copy_region(). */
bool khrn_tile_copy_region(KHRN_IMAGE_WRAP_T *dst, uint32_t dx, uint32_t dy, uint32_t w,
                           uint32_t h, const KHRN_IMAGE_WRAP_T *src, uint32_t sx, uint32_t sy);

#ifdef __cplusplus
}
#endif

#endif
