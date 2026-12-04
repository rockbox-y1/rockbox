/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2026 The Rockbox contributors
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

#include "config.h"
#define _SYSTEM_WITH_JNI /* for getJavaEnvironment */
#include "system.h"
#include "debug.h"
#include "brightness-innioasis.h"
#include <jni.h>

#ifdef INNIOASIS_Y1

/* External references to JNI environment and service */
extern jclass RockboxService_class;
extern jobject RockboxService_instance;

/* Method IDs for Java methods */
static jmethodID android_set_brightness_method = NULL;
static jmethodID android_get_brightness_percent_method = NULL;

/* Set Android brightness to a specific percentage (0-100) */
void backlight_hw_brightness(int percent)
{
    /* may run on the power/backlight path, so use the current thread's env */
    JNIEnv *env = getJavaEnvironment();
    if (env == NULL || RockboxService_instance == NULL || RockboxService_class == NULL)
        return;

    /* Get method ID if not already cached */
    if (android_set_brightness_method == NULL) {
        android_set_brightness_method = (*env)->GetMethodID(env, RockboxService_class,
                                                     "setAndroidBrightnessPercent", "(I)I");
        if (android_set_brightness_method == NULL) {
            (*env)->ExceptionClear(env);
            return;
        }
    }

    /* Call the Java method */
    (*env)->CallIntMethod(env, RockboxService_instance,
                          android_set_brightness_method, (jint)percent);
    if ((*env)->ExceptionCheck(env))
        (*env)->ExceptionClear(env);
}

/* Get current Android brightness as percentage (0-100) */
int android_brightness_get_percent(void)
{
    JNIEnv *env = getJavaEnvironment();
    /* Check if JNI environment and service are available */
    if (env == NULL || RockboxService_instance == NULL) {
        return 100; /* Default to 100% if not ready */
    }

    /* Get method ID if not already cached */
    if (android_get_brightness_percent_method == NULL) {
        android_get_brightness_percent_method = (*env)->GetMethodID(env, RockboxService_class,
                                                         "getAndroidBrightnessPercent", "()I");
        if (android_get_brightness_percent_method == NULL) {
            (*env)->ExceptionClear(env);
            return 100; /* Default to 100% on error */
        }
    }

    /* Call the Java method */
    jint result = (*env)->CallIntMethod(env, RockboxService_instance,
                                        android_get_brightness_percent_method);

    /* Check for exceptions */
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
        return 100; /* Default to 100% on error */
    }

    return (int)result;
}

/* placeholders, android does this system-wide */
bool backlight_hw_init(void){
    return true;
}
void backlight_hw_on(void){
    return;
}
void backlight_hw_off(void){
    return;
}

#endif /* INNIOASIS_Y1 */
