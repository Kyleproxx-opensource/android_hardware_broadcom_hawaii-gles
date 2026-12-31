#
# Copyright (C) 2026 The LineageOS Project
# SPDX-License-Identifier: Apache-2.0
#
# The OpenGL ES driver for the VideoCore IV GPU: Broadcom's published source (vmcsx, BSD licence)
# and what connects it to Android and to libuip (android).
#
ifeq ($(TARGET_BOARD_PLATFORM),hawaii)

LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)

LOCAL_MODULE := libGLES_hawaii
LOCAL_PROPRIETARY_MODULE := true
LOCAL_MODULE_RELATIVE_PATH := egl
LOCAL_MODULE_TAGS := optional

LOCAL_SRC_FILES := \
    android/cl_check.cpp \
    android/egl_android.cpp \
    android/khrn_hw_queue.cpp \
    android/khronos_main.c \
    android/tile_copy.cpp

LOCAL_SRC_FILES += \
    vmcsx/interface/khronos/common/khrn_client.c \
    vmcsx/interface/khronos/common/khrn_client_cache.c \
    vmcsx/interface/khronos/common/khrn_client_global_image_map.c \
    vmcsx/interface/khronos/common/khrn_client_pointermap.c \
    vmcsx/interface/khronos/common/khrn_client_vector.c \
    vmcsx/interface/khronos/common/khrn_int_hash.c \
    vmcsx/interface/khronos/common/khrn_int_image.c \
    vmcsx/interface/khronos/common/khrn_int_util.c \
    vmcsx/interface/khronos/common/selfhosted/khrn_client_platform_selfhosted.c \
    vmcsx/interface/khronos/common/vcos/khrn_client_platform_vcos.c \
    vmcsx/interface/khronos/egl/egl_client.c \
    vmcsx/interface/khronos/egl/egl_client_config.c \
    vmcsx/interface/khronos/egl/egl_client_context.c \
    vmcsx/interface/khronos/egl/egl_client_surface.c \
    vmcsx/interface/khronos/ext/egl_brcm_driver_monitor_client.c \
    vmcsx/interface/khronos/ext/egl_brcm_flush_client.c \
    vmcsx/interface/khronos/ext/egl_brcm_global_image_client.c \
    vmcsx/interface/khronos/ext/egl_brcm_perf_monitor_client.c \
    vmcsx/interface/khronos/ext/egl_khr_image_client.c \
    vmcsx/interface/khronos/ext/egl_khr_lock_surface_client.c \
    vmcsx/interface/khronos/ext/egl_khr_sync_client.c \
    vmcsx/interface/khronos/ext/gl_oes_draw_texture_client.c \
    vmcsx/interface/khronos/ext/gl_oes_egl_image_client.c \
    vmcsx/interface/khronos/ext/gl_oes_framebuffer_object.c \
    vmcsx/interface/khronos/ext/gl_oes_query_matrix.c \
    vmcsx/interface/khronos/glxx/glxx_client.c \
    vmcsx/interface/vcos/generic/vcos_abort.c \
    vmcsx/interface/vcos/generic/vcos_generic_blockpool.c \
    vmcsx/interface/vcos/generic/vcos_generic_event_flags.c \
    vmcsx/interface/vcos/generic/vcos_generic_named_sem.c \
    vmcsx/interface/vcos/generic/vcos_generic_reentrant_mtx.c \
    vmcsx/interface/vcos/generic/vcos_init.c \
    vmcsx/interface/vcos/generic/vcos_logcat.c \
    vmcsx/interface/vcos/generic/vcos_mem_from_malloc.c \
    vmcsx/interface/vcos/generic/vcos_msgqueue.c \
    vmcsx/interface/vcos/pthreads/vcos_pthreads.c \
    vmcsx/middleware/khronos/common/2708/bf_common.c \
    vmcsx/middleware/khronos/common/2708/khrn_copy_buffer_4.c \
    vmcsx/middleware/khronos/common/2708/khrn_fmem_4.c \
    vmcsx/middleware/khronos/common/2708/khrn_hw_4.c \
    vmcsx/middleware/khronos/common/2708/khrn_image_4.c \
    vmcsx/middleware/khronos/common/2708/khrn_interlock_4.c \
    vmcsx/middleware/khronos/common/2708/khrn_nmem_4.c \
    vmcsx/middleware/khronos/common/2708/khrn_pool_4.c \
    vmcsx/middleware/khronos/common/2708/khrn_render_state_4.c \
    vmcsx/middleware/khronos/common/2708/khrn_worker_4.c \
    vmcsx/middleware/khronos/common/khrn_color.c \
    vmcsx/middleware/khronos/common/khrn_fleaky_map.c \
    vmcsx/middleware/khronos/common/khrn_image.c \
    vmcsx/middleware/khronos/common/khrn_interlock.c \
    vmcsx/middleware/khronos/common/khrn_llat.c \
    vmcsx/middleware/khronos/common/khrn_map.c \
    vmcsx/middleware/khronos/common/khrn_map_64.c \
    vmcsx/middleware/khronos/common/khrn_math.c \
    vmcsx/middleware/khronos/common/khrn_misc.c \
    vmcsx/middleware/khronos/common/khrn_tformat.c \
    vmcsx/middleware/khronos/egl/egl_disp.c \
    vmcsx/middleware/khronos/egl/server_egl.c \
    vmcsx/middleware/khronos/ext/egl_brcm_driver_monitor.c \
    vmcsx/middleware/khronos/ext/egl_brcm_global_image.c \
    vmcsx/middleware/khronos/ext/egl_brcm_global_image_id.c \
    vmcsx/middleware/khronos/ext/egl_brcm_perf_monitor.c \
    vmcsx/middleware/khronos/ext/egl_khr_image.c \
    vmcsx/middleware/khronos/ext/gl_oes_draw_texture.c \
    vmcsx/middleware/khronos/ext/gl_oes_egl_image.c \
    vmcsx/middleware/khronos/ext/gl_oes_query_matrix.c \
    vmcsx/middleware/khronos/gl11/2708/gl11_shader_4.c \
    vmcsx/middleware/khronos/gl11/2708/gl11_shadercache_4.c \
    vmcsx/middleware/khronos/gl11/2708/gl11_support_4.c \
    vmcsx/middleware/khronos/gl11/gl11_matrix.c \
    vmcsx/middleware/khronos/gl11/gl11_server.c \
    vmcsx/middleware/khronos/gl20/2708/gl20_shader_4.c \
    vmcsx/middleware/khronos/gl20/2708/gl20_support_4.c \
    vmcsx/middleware/khronos/gl20/gl20_program.c \
    vmcsx/middleware/khronos/gl20/gl20_server.c \
    vmcsx/middleware/khronos/gl20/gl20_shader.c \
    vmcsx/middleware/khronos/glsl/2708/glsl_allocator_4.c \
    vmcsx/middleware/khronos/glsl/2708/glsl_fpu_4.c \
    vmcsx/middleware/khronos/glsl/2708/glsl_qdisasm_4.c \
    vmcsx/middleware/khronos/glsl/2708/glsl_scheduler_4.c \
    vmcsx/middleware/khronos/glsl/2708/glsl_verify_4.c \
    vmcsx/middleware/khronos/glsl/glsl_ast.c \
    vmcsx/middleware/khronos/glsl/glsl_ast_print.c \
    vmcsx/middleware/khronos/glsl/glsl_ast_visitor.c \
    vmcsx/middleware/khronos/glsl/glsl_builders.c \
    vmcsx/middleware/khronos/glsl/glsl_compiler.c \
    vmcsx/middleware/khronos/glsl/glsl_const_functions.c \
    vmcsx/middleware/khronos/glsl/glsl_dataflow.c \
    vmcsx/middleware/khronos/glsl/glsl_dataflow_print.c \
    vmcsx/middleware/khronos/glsl/glsl_dataflow_visitor.c \
    vmcsx/middleware/khronos/glsl/glsl_errors.c \
    vmcsx/middleware/khronos/glsl/glsl_fastmem.c \
    vmcsx/middleware/khronos/glsl/glsl_globals.c \
    vmcsx/middleware/khronos/glsl/glsl_header.c \
    vmcsx/middleware/khronos/glsl/glsl_intern.c \
    vmcsx/middleware/khronos/glsl/glsl_map.c \
    vmcsx/middleware/khronos/glsl/glsl_mendenhall.c \
    vmcsx/middleware/khronos/glsl/glsl_stringbuilder.c \
    vmcsx/middleware/khronos/glsl/glsl_symbols.c \
    vmcsx/middleware/khronos/glsl/lex.yy.c \
    vmcsx/middleware/khronos/glsl/prepro/glsl_prepro_directive.c \
    vmcsx/middleware/khronos/glsl/prepro/glsl_prepro_eval.c \
    vmcsx/middleware/khronos/glsl/prepro/glsl_prepro_expand.c \
    vmcsx/middleware/khronos/glsl/prepro/glsl_prepro_macro.c \
    vmcsx/middleware/khronos/glsl/prepro/glsl_prepro_token.c \
    vmcsx/middleware/khronos/glsl/y.tab.c \
    vmcsx/middleware/khronos/glxx/2708/glxx_attr_sort_4.c \
    vmcsx/middleware/khronos/glxx/2708/glxx_hw_4.c \
    vmcsx/middleware/khronos/glxx/2708/glxx_inner_4.c \
    vmcsx/middleware/khronos/glxx/2708/glxx_shader_4.c \
    vmcsx/middleware/khronos/glxx/glxx_buffer.c \
    vmcsx/middleware/khronos/glxx/glxx_framebuffer.c \
    vmcsx/middleware/khronos/glxx/glxx_renderbuffer.c \
    vmcsx/middleware/khronos/glxx/glxx_server.c \
    vmcsx/middleware/khronos/glxx/glxx_server_cr.c \
    vmcsx/middleware/khronos/glxx/glxx_shared.c \
    vmcsx/middleware/khronos/glxx/glxx_texture.c

LOCAL_C_INCLUDES := \
    $(LOCAL_PATH)/compat \
    $(LOCAL_PATH)/vmcsx \
    $(LOCAL_PATH)/vmcsx/interface/vcos \
    $(LOCAL_PATH)/vmcsx/interface/vcos/pthreads \
    $(LOCAL_PATH)/vmcsx/interface/khronos/include \
    $(LOCAL_PATH)/vmcsx/middleware/khronos/common \
    hardware/broadcom/hawaii/gralloc

LOCAL_CFLAGS := \
    -DLOG_TAG=\"libhgl\" \
    -DGL_GLEXT_PROTOTYPES -DEGL_EGLEXT_PROTOTYPES \
    -D__CC_ARM -D__VIDEOCORE4__ -D__HERA_V3D__ -D_ATHENA_ -DBRCM_V3D_OPT=1 -DBCG_FB_LAYOUT \
    -DNO_OPENVG -DRPC_DIRECT -DRPC_DIRECT_MULTI -DDIRECT_RENDERING -DUNIFORM_LOCATION_IS_16_BIT \
    -DHAVE_PRCTL \
    -include $(LOCAL_PATH)/compat/compat.h \
    -O3 -w -Wno-error=pointer-to-int-cast -Wno-error=int-to-pointer-cast
LOCAL_CONLYFLAGS := -std=gnu89

# Broadcom's code was written for GCC
LOCAL_CLANG := false
LOCAL_ARM_MODE := arm

LOCAL_SHARED_LIBRARIES := libcutils liblog libhardware libutils libsync libuip

include $(BUILD_SHARED_LIBRARY)

include $(call all-makefiles-under,$(LOCAL_PATH))

endif
