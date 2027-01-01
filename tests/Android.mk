LOCAL_PATH := $(call my-dir)
include $(CLEAR_VARS)
LOCAL_MODULE := gles_open_egltest
LOCAL_MODULE_TAGS := tests
LOCAL_SRC_FILES := egltest.cpp
LOCAL_CFLAGS := -DEGL_EGLEXT_PROTOTYPES -DGL_GLEXT_PROTOTYPES -Wno-everything
LOCAL_SHARED_LIBRARIES := libGLES_hawaii
include $(BUILD_EXECUTABLE)

include $(CLEAR_VARS)
LOCAL_MODULE := gles_open_drawtest
LOCAL_MODULE_TAGS := tests
LOCAL_SRC_FILES := drawtest.cpp
LOCAL_CFLAGS := -Wno-everything
LOCAL_SHARED_LIBRARIES := libGLES_hawaii
include $(BUILD_EXECUTABLE)

# the same with the driver of the system
include $(CLEAR_VARS)
LOCAL_MODULE := gles_drawtest
LOCAL_MODULE_TAGS := tests
LOCAL_SRC_FILES := drawtest.cpp
LOCAL_CFLAGS := -Wno-everything
LOCAL_SHARED_LIBRARIES := libEGL libGLESv2
include $(BUILD_EXECUTABLE)

include $(CLEAR_VARS)
LOCAL_MODULE := gles_open_windowtest
LOCAL_MODULE_TAGS := tests
LOCAL_SRC_FILES := windowtest.cpp
LOCAL_CFLAGS := -Wno-everything
LOCAL_SHARED_LIBRARIES := libGLES_hawaii libgui libui libutils libbinder
include $(BUILD_EXECUTABLE)

include $(CLEAR_VARS)
LOCAL_MODULE := gles_windowtest
LOCAL_MODULE_TAGS := tests
LOCAL_SRC_FILES := windowtest.cpp
LOCAL_CFLAGS := -Wno-everything -DSYSTEM_EGL
LOCAL_SHARED_LIBRARIES := libEGL libGLESv2 libgui libui libutils libbinder
include $(BUILD_EXECUTABLE)

include $(CLEAR_VARS)
LOCAL_MODULE := gles_open_configtest
LOCAL_MODULE_TAGS := tests
LOCAL_SRC_FILES := configtest.cpp
LOCAL_CFLAGS := -Wno-everything
LOCAL_SHARED_LIBRARIES := libGLES_hawaii
include $(BUILD_EXECUTABLE)

include $(CLEAR_VARS)
LOCAL_MODULE := gles_configtest
LOCAL_MODULE_TAGS := tests
LOCAL_SRC_FILES := configtest.cpp
LOCAL_CFLAGS := -Wno-everything
LOCAL_SHARED_LIBRARIES := libEGL libGLESv2
include $(BUILD_EXECUTABLE)

include $(CLEAR_VARS)
LOCAL_MODULE := gles_open_buffertest
LOCAL_MODULE_TAGS := tests
LOCAL_SRC_FILES := buffertest.cpp
LOCAL_CFLAGS := -Wno-everything
LOCAL_SHARED_LIBRARIES := libGLES_hawaii libui libutils
include $(BUILD_EXECUTABLE)

include $(CLEAR_VARS)
LOCAL_MODULE := gles_buffertest
LOCAL_MODULE_TAGS := tests
LOCAL_SRC_FILES := buffertest.cpp
LOCAL_CFLAGS := -Wno-everything
LOCAL_SHARED_LIBRARIES := libEGL libGLESv2 libui libutils
include $(BUILD_EXECUTABLE)

include $(CLEAR_VARS)
LOCAL_MODULE := gles_open_bindtest
LOCAL_MODULE_TAGS := tests
LOCAL_SRC_FILES := bindtest.cpp
LOCAL_CFLAGS := -Wno-everything
LOCAL_SHARED_LIBRARIES := libGLES_hawaii
include $(BUILD_EXECUTABLE)

include $(CLEAR_VARS)
LOCAL_MODULE := gles_bindtest
LOCAL_MODULE_TAGS := tests
LOCAL_SRC_FILES := bindtest.cpp
LOCAL_CFLAGS := -Wno-everything
LOCAL_SHARED_LIBRARIES := libEGL libGLESv2
include $(BUILD_EXECUTABLE)

include $(CLEAR_VARS)
LOCAL_MODULE := gles_open_gl1test
LOCAL_MODULE_TAGS := tests
LOCAL_SRC_FILES := gl1test.cpp
LOCAL_CFLAGS := -Wno-everything -DGL_GLEXT_PROTOTYPES
LOCAL_SHARED_LIBRARIES := libGLES_hawaii
include $(BUILD_EXECUTABLE)

include $(CLEAR_VARS)
LOCAL_MODULE := gles_gl1test
LOCAL_MODULE_TAGS := tests
LOCAL_SRC_FILES := gl1test.cpp
LOCAL_CFLAGS := -Wno-everything -DGL_GLEXT_PROTOTYPES
LOCAL_SHARED_LIBRARIES := libEGL libGLESv1_CM
include $(BUILD_EXECUTABLE)

include $(CLEAR_VARS)
LOCAL_MODULE := gles_readertest
LOCAL_MODULE_TAGS := tests
LOCAL_SRC_FILES := readertest.cpp
LOCAL_CFLAGS := -Wno-everything
LOCAL_SHARED_LIBRARIES := libEGL libGLESv2 libgui libui libutils libbinder
include $(BUILD_EXECUTABLE)

include $(CLEAR_VARS)
LOCAL_MODULE := gles_limittest
LOCAL_MODULE_TAGS := tests
LOCAL_SRC_FILES := limittest.cpp
LOCAL_CFLAGS := -Wno-everything
LOCAL_SHARED_LIBRARIES := libEGL libGLESv2
include $(BUILD_EXECUTABLE)

include $(CLEAR_VARS)
LOCAL_MODULE := gles_speedtest
LOCAL_MODULE_TAGS := tests
LOCAL_SRC_FILES := speedtest.cpp
LOCAL_CFLAGS := -Wno-everything
LOCAL_SHARED_LIBRARIES := libEGL libGLESv2 libgui libui libutils libbinder
include $(BUILD_EXECUTABLE)
