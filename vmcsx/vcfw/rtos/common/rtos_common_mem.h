/*
 * Copyright (C) 2026 The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * The driver's memory manager is the one in libuip. This gives its functions the names and
 * arguments that the driver knows. Memory never moves, so locking only counts.
 */
#ifndef COMMON_MEM_H
#define COMMON_MEM_H

#include <stdint.h>
#include "vcinclude/common.h"

#define RCM_ALIGNOF(T) __alignof__(T)
#define RCM_INLINE static inline

#ifdef __cplusplus
extern "C" {
#endif

typedef void *MEM_HANDLE_T;
#define MEM_HANDLE_INVALID ((MEM_HANDLE_T)0)
#define MEM_INVALID_HANDLE MEM_HANDLE_INVALID
extern MEM_HANDLE_T MEM_EMPTY_STRING_HANDLE;
extern MEM_HANDLE_T MEM_ZERO_SIZE_HANDLE;

/* Without any flag it is ordinary memory, which the GPU cannot see. libuip clears memory unless
 * told not to, and does not know the flags that are 1 << 16 and above. */
typedef enum {
    MEM_FLAG_NONE             = 0,
    MEM_FLAG_NORMAL           = 0,
    MEM_FLAG_INIT             = 0,
    MEM_FLAG_DIRECT           = 1 << 3,     /* not cached by the CPU */
    MEM_FLAG_L1_NONALLOCATING = MEM_FLAG_DIRECT,
    MEM_FLAG_NO_INIT          = 1 << 5,
    MEM_FLAG_USER             = 1 << 7,
    MEM_FLAG_DISCARDABLE      = 1 << 16,
    MEM_FLAG_EXECUTABLE       = 1 << 17,
    MEM_FLAG_ZERO             = 1 << 18,
    MEM_FLAG_HINT_GROW        = 1 << 19,
    MEM_FLAG_RESIZEABLE       = 1 << 20,
    MEM_FLAG_RETAINED         = 1 << 21,
} MEM_FLAG_T;

/* how hard to try; not used */
typedef enum {
    MEM_COMPACT_NONE,
    MEM_COMPACT_NORMAL,
    MEM_COMPACT_DISCARD,
    MEM_COMPACT_ALL,
} mem_compact_mode_t;

typedef void (*MEM_TERM_T)(void *, uint32_t);

typedef struct {
    MEM_HANDLE_T mh_handle;
    uint32_t offset;
} MEM_HANDLE_OFFSET_T;

int mem_init(void);
void mem_term(void);
void mem_shrink(void);
uint32_t mem_get_free_space(void);

MEM_HANDLE_T mem_alloc_ex(uint32_t size, uint32_t align, uint32_t flags, const char *desc);
MEM_HANDLE_T mem_strdup_ex(const char *str, const char *desc);
int mem_resize_ex(MEM_HANDLE_T handle, uint32_t size);
/* part of a gralloc buffer */
MEM_HANDLE_T mem_wrap(void *virt, uint32_t size, uint32_t align, uint32_t flags, const char *desc);

void mem_acquire(MEM_HANDLE_T handle);
void mem_release(MEM_HANDLE_T handle);
int mem_retain(MEM_HANDLE_T handle);
void mem_unretain(MEM_HANDLE_T handle);
void mem_acquire_retain(MEM_HANDLE_T handle);
void mem_unretain_release_multiple(MEM_HANDLE_OFFSET_T *handles, uint32_t n);

void *mem_lock(MEM_HANDLE_T handle);
void mem_unlock(MEM_HANDLE_T handle);
/* gives addresses for the GPU, and makes its queue wait for those who still write there */
void mem_lock_multiple(void **phys, MEM_HANDLE_OFFSET_T *handles, uint32_t n);
void mem_unlock_multiple(MEM_HANDLE_OFFSET_T *handles, uint32_t n);

uint32_t mem_get_size(MEM_HANDLE_T handle);
uint32_t mem_get_align(MEM_HANDLE_T handle);
uint32_t mem_get_flags(MEM_HANDLE_T handle);
uint32_t mem_get_ref_count(MEM_HANDLE_T handle);
void mem_set_term(MEM_HANDLE_T handle, MEM_TERM_T term);
MEM_TERM_T mem_get_term(MEM_HANDLE_T handle);
void mem_set_user_flag(MEM_HANDLE_T handle, int flag);
void mem_abandon(MEM_HANDLE_T handle);

/* bare blocks for the GPU */
uint32_t mem_get_legacy_size(void);
void *mem_alloc_legacy_ex(uint32_t flags);
void mem_free_legacy(void *ptr);

/* the driver has one more argument in these */
#define mem_alloc_ex(size, align, flags, desc, mode) mem_alloc_ex(size, align, flags, desc)
#define mem_alloc(size, align, flags, desc) mem_alloc_ex(size, align, flags, desc, MEM_COMPACT_ALL)
#define mem_strdup_ex(str, mode) mem_strdup_ex(str, "mem_strdup")
#define mem_strdup(str) mem_strdup_ex(str, MEM_COMPACT_ALL)
#define mem_resize_ex(handle, size, mode) mem_resize_ex(handle, size)
#define mem_resize(handle, size) mem_resize_ex(handle, size, MEM_COMPACT_ALL)
#define mem_set_desc(handle, desc) ((void)0)

#define MEM_ALLOC_STRUCT_EX(type, mode) \
    mem_alloc_ex(sizeof(type), RCM_ALIGNOF(type), MEM_FLAG_NONE, #type, mode)
#define MEM_ALLOC_STRUCT(type) MEM_ALLOC_STRUCT_EX(type, MEM_COMPACT_ALL)

static inline void *mem_maybe_lock(MEM_HANDLE_T handle)
{
    return handle ? mem_lock(handle) : NULL;
}

static inline void mem_maybe_unlock(MEM_HANDLE_T handle)
{
    if (handle)
        mem_unlock(handle);
}

/* only gives the reference back if it is not the last one */
static inline int mem_try_release(MEM_HANDLE_T handle)
{
    if (mem_get_ref_count(handle) == 1)
        return 0;
    mem_release(handle);
    return 1;
}

#ifdef __cplusplus
}
#endif

#define MEM_ASSIGN(x, y)                        \
    do {                                        \
        MEM_HANDLE_T mem_assign_new = (y);      \
        if (mem_assign_new != MEM_INVALID_HANDLE) \
            mem_acquire(mem_assign_new);        \
        if ((x) != MEM_INVALID_HANDLE)          \
            mem_release(x);                     \
        (x) = mem_assign_new;                   \
    } while (0)

#endif
