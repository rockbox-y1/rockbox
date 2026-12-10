/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (c) 2010 Thomas Martitz
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
 * KIND, either express or implied.
 *
 ****************************************************************************/


#include <jni.h>
#include <string.h>
#include "config.h"
#include "system.h"
#include "kernel.h"
#include "lcd.h"
#include "button.h"
#include "debug.h"
#if (CONFIG_PLATFORM & PLATFORM_ANDROID)
#include "powermgmt.h" /* android_update_wakelock */
#endif

extern JNIEnv *env_ptr;
extern jobject RockboxService_instance;

static jobject RockboxFramebuffer_instance;
static jmethodID java_lcd_update;
static jmethodID java_lcd_update_rect;

static jclass    AndroidRect_class;
static jmethodID AndroidRect_constructor;

static int dpi;
static int scroll_threshold;
static bool display_on;
static bool connected;
#if (CONFIG_PLATFORM & PLATFORM_ANDROID)
static bool android_screen_on = false;
bool android_screen_is_on(void) { return android_screen_on; }
#endif

/* this might actually be called before lcd_init_device() or even main(), so
 * be sure to only access static storage initalized at library loading,
 * and not more */
static void connect_with_java(JNIEnv* env, jobject fb_instance)
{
    JNIEnv e = *env;

    jclass fb_class = e->GetObjectClass(env, fb_instance);

    /* cache update functions */
    java_lcd_update      = e->GetMethodID(env, fb_class,
                                         "update",
                                         "(Ljava/nio/ByteBuffer;)V");
    if (java_lcd_update == NULL) {
        DEBUGF("JNI: failed to get update method ID\n");
        e->ExceptionClear(env);
        return;
    }

    java_lcd_update_rect = e->GetMethodID(env, fb_class,
                                         "update",
                                         "(Ljava/nio/ByteBuffer;"
                                          "Landroid/graphics/Rect;)V");
    if (java_lcd_update_rect == NULL) {
        DEBUGF("JNI: failed to get update_rect method ID\n");
        e->ExceptionClear(env);
        return;
    }

    jmethodID get_dpi    = e->GetMethodID(env, fb_class,
                                         "getDpi", "()I");
    if (get_dpi == NULL) {
        DEBUGF("JNI: failed to get getDpi method ID\n");
        e->ExceptionClear(env);
        return;
    }

    jmethodID thresh     = e->GetMethodID(env, fb_class,
                                         "getScrollThreshold", "()I");
    if (thresh == NULL) {
        DEBUGF("JNI: failed to get getScrollThreshold method ID\n");
        e->ExceptionClear(env);
        return;
    }

    /* these don't change with new instances so call them now */
    dpi                  = e->CallIntMethod(env, fb_instance, get_dpi);
    if (e->ExceptionCheck(env)) {
        DEBUGF("JNI exception in connect_with_java (getDpi)\n");
        e->ExceptionDescribe(env);
        e->ExceptionClear(env);
    }

    scroll_threshold     = e->CallIntMethod(env, fb_instance, thresh);
    if (e->ExceptionCheck(env)) {
        DEBUGF("JNI exception in connect_with_java (getScrollThreshold)\n");
        e->ExceptionDescribe(env);
        e->ExceptionClear(env);
    }

    AndroidRect_constructor = e->GetMethodID(env, AndroidRect_class,
                                         "<init>", "(IIII)V");
    if (AndroidRect_constructor == NULL) {
        DEBUGF("JNI: failed to get Rect constructor ID\n");
        e->ExceptionClear(env);
    }
}

/*
 * Do nothing here and connect with the java object later (if it isn't already)
 */
void lcd_init_device(void)
{
}

void lcd_update(void)
{
    if (display_on)
    {
        JNIEnv e = *env_ptr;
        jobject buffer = e->NewDirectByteBuffer(env_ptr, FBADDR(0,0),
                                               (jlong) FRAMEBUFFER_SIZE);

        e->CallVoidMethod(env_ptr, RockboxFramebuffer_instance,
                                   java_lcd_update, buffer);

        /* check for jni exceptions that may have occurred during the call */
        if (e->ExceptionCheck(env_ptr)) {
            DEBUGF("JNI exception in lcd_update (CallVoidMethod)\n");
            e->ExceptionDescribe(env_ptr);
            e->ExceptionClear(env_ptr);
        }

        e->DeleteLocalRef(env_ptr, buffer);
    }
}

void lcd_update_rect(int x, int y, int width, int height)
{
    if (display_on)
    {
        JNIEnv e = *env_ptr;
        jobject buffer = e->NewDirectByteBuffer(env_ptr, FBADDR(0,0),
                                                   (jlong) FRAMEBUFFER_SIZE);
        jobject rect = e->NewObject(env_ptr, AndroidRect_class, AndroidRect_constructor,
                                        x, y, x + width, y + height);
        e->CallVoidMethod(env_ptr, RockboxFramebuffer_instance,
                                   java_lcd_update_rect, buffer, rect);

        /* check for jni exceptions that may have occurred during the call */
        if (e->ExceptionCheck(env_ptr)) {
            DEBUGF("JNI exception in lcd_update_rect (CallVoidMethod)\n");
            e->ExceptionDescribe(env_ptr);
            e->ExceptionClear(env_ptr);
        }

        e->DeleteLocalRef(env_ptr, buffer);
        e->DeleteLocalRef(env_ptr, rect);
    }
}

/*
 * this is called when the surface is created, which called is everytime
 * the activity is brought in front and the RockboxFramebuffer gains focus
 *
 * Note this is considered interrupt context
 */
JNIEXPORT void JNICALL
Java_org_rockbox_RockboxFramebuffer_surfaceCreated(JNIEnv *env, jobject this,
                                                     jobject surfaceholder)
{
    (void)surfaceholder;
    jclass rect;

    /* Update RockboxFramebuffer_instance */
    RockboxFramebuffer_instance = (*env)->NewGlobalRef(env, this);
    rect = (*env)->FindClass(env, "android/graphics/Rect");
    AndroidRect_class = (*env)->NewGlobalRef(env, rect);
    /* possibly a new instance - reconnect */
    if (!connected)
    {
        connect_with_java(env, this);
        connected = true;
    }
    display_on = true;
#if (CONFIG_PLATFORM & PLATFORM_ANDROID)
    android_screen_on = true;
    android_update_wakelock(); /* screen on: wakelock only needed with screen off */
#endif

    /* need to wait for button_queue to be valid to post to */
    wait_rockbox_ready();

    send_event(LCD_EVENT_ACTIVATION, NULL);
    /* Force an update, since the newly created surface is initially black
     * waiting for the next normal update results in a longish black screen */
    button_queue_post(BUTTON_REDRAW, 0);
}

/*
 * the surface is destroyed everytime the RockboxFramebuffer loses focus and
 * goes invisible
 */
JNIEXPORT void JNICALL
Java_org_rockbox_RockboxFramebuffer_surfaceDestroyed(JNIEnv *e, jobject this,
                                                    jobject surfaceholder)
{
    (void)surfaceholder;

#if (CONFIG_PLATFORM & PLATFORM_ANDROID)
    android_screen_on = false;
    android_update_wakelock(); /* screen off: hold wakelock if a timer is armed */
#endif

    /* only delete if the destroyed surface is the one currently in use to
     * to avoid black screens (empty framebuffers) when there is a race
     * condition with a newly created surface (eg. when the screen is turned
     * back on) */
    if ((*e)->IsSameObject(e, this, RockboxFramebuffer_instance))
    {
        display_on = false;

        (*e)->DeleteGlobalRef(e, RockboxFramebuffer_instance);
        RockboxFramebuffer_instance = NULL;
        (*e)->DeleteGlobalRef(e, AndroidRect_class);
        AndroidRect_class = NULL;
    }
}

#ifdef INNIOASIS_Y1
/* the Y1 Java side does its own cleanup in surfaceDestroyed() and then calls
 * this to run the native part */
JNIEXPORT void JNICALL
Java_org_rockbox_RockboxFramebuffer_surfaceDestroyedNative(JNIEnv *e, jobject this,
                                                            jobject surfaceholder)
{
    Java_org_rockbox_RockboxFramebuffer_surfaceDestroyed(e, this, surfaceholder);
}
#endif

bool lcd_active(void)
{
    return display_on;
}

int lcd_get_dpi(void)
{
    return dpi;
}

int touchscreen_get_scroll_threshold(void)
{
    return scroll_threshold;
}
