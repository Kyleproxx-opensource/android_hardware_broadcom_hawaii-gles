/*
 * Copyright (C) 2026 The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef CL_CHECK_H
#define CL_CHECK_H

#include <stdint.h>

/* "args" are the job's: begin and end of the bin list, begin and end of the render list */
bool cl_check(const uint32_t args[4], uint32_t binAddr, uint32_t binSize, bool verbose);

#endif
