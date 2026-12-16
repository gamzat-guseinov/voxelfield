LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)
LOCAL_MODULE := main
SDL_PATH := ../SDL
LOCAL_C_INCLUDES := $(LOCAL_PATH)/$(SDL_PATH)/include $(LOCAL_PATH)
LOCAL_SRC_FILES := main.c map.c maps_small.c maps_big.c world.c render.c audio.c post.c camfx.c glass.c gles_compat.c
LOCAL_CFLAGS := -std=gnu11 -O2
LOCAL_SHARED_LIBRARIES := SDL2
LOCAL_LDLIBS := -lGLESv2 -lEGL -llog -ldl -lm
include $(BUILD_SHARED_LIBRARY)
