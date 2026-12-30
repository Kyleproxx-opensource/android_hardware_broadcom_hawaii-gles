/*
 * Copyright (C) 2026 The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Starts and stops the driver.
 */
#include <pthread.h>

#include "interface/khronos/common/khrn_client.h"
#include "interface/khronos/common/khrn_int_common.h"
#include "interface/vcos/vcos.h"
#include "middleware/khronos/common/khrn_hw.h"
#include "middleware/khronos/common/khrn_misc.h"

extern void egl_server_startup_hack(void);

static pthread_once_t once = PTHREAD_ONCE_INIT;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static VCOS_EVENT_T event;
static int users;

static void init(void)
{
    vcos_init();
    vcos_event_create(&event, "GPU");
    khrn_specify_event(&event);     /* set whenever a job is done */
    client_process_attach();
}

void khronos_init(void)
{
    pthread_once(&once, init);
}

/* one for each user of the display */
void egl_server_init(void)
{
    pthread_mutex_lock(&lock);
    if (users++ == 0)
        egl_server_startup_hack();
    pthread_mutex_unlock(&lock);
}

void khronos_exit(void)
{
    pthread_mutex_lock(&lock);
    if (users && --users == 0) {
        CLIENT_PROCESS_STATE_T *process = client_egl_get_process_state(NULL, (EGLDisplay)1,
                                                                       EGL_FALSE);
        if (process)
            client_process_state_term(process);
        khrn_misc_try_unload_impl();
    }
    pthread_mutex_unlock(&lock);
}
