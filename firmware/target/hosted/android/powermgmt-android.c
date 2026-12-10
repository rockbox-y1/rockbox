/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2010 by Thomas Martitz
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
#include <stdbool.h>
#include "config.h"
#define _SYSTEM_WITH_JNI /* for getJavaEnvironment */
#include "system.h"
#ifdef INNIOASIS_Y1
#include "power.h"
#endif

extern jclass  RockboxService_class;
extern jobject RockboxService_instance;

static jfieldID __battery_level;
#ifdef INNIOASIS_Y1
static jfieldID __plugged_status;
static jfieldID __is_charging;
static jfieldID __battery_time_remaining;
#endif
static jobject BatteryMonitor_instance;

static void new_battery_monitor(void)
{
    /* may be called from the power thread, so use the current thread's env */
    JNIEnv *env = getJavaEnvironment();
    if (env == NULL)
        return;
    jclass class = (*env)->FindClass(env, "org/rockbox/monitors/BatteryMonitor");
    if (class == NULL) {
        (*env)->ExceptionClear(env);
        return;
    }
    jmethodID constructor = (*env)->GetMethodID(env, class,
                                            "<init>",
                                            "(Landroid/content/Context;)V");
    jobject inst = (*env)->NewObject(env, class,
                                     constructor,
                                     RockboxService_instance);
    BatteryMonitor_instance = (*env)->NewGlobalRef(env, inst);
    (*env)->DeleteLocalRef(env, inst);

    /* cache the battery level field id */
    __battery_level = (*env)->GetFieldID(env, class, "mBattLevel", "I");
#ifdef INNIOASIS_Y1
    /* cache the charging type field id */
    __plugged_status = (*env)->GetFieldID(env, class, "mPlugged", "I");
    /* cache the charging status field id */
    __is_charging = (*env)->GetFieldID(env, class, "mCharging", "I");

    /* cache the battery time field id */
    __battery_time_remaining = (*env)->GetFieldID(env, class, "mEstimatedMinutes", "I");
#endif
    (*env)->DeleteLocalRef(env, class);
}

int _battery_level(void)
{
    JNIEnv *env = getJavaEnvironment();
    if (env == NULL)
        return -1;
    if (!BatteryMonitor_instance)
        new_battery_monitor();
    return (*env)->GetIntField(env, BatteryMonitor_instance, __battery_level);
}

#ifdef INNIOASIS_Y1
unsigned int power_input_status(void)
{
    JNIEnv *env = getJavaEnvironment();
    if (env == NULL)
        return POWER_INPUT_NONE;
    if (!BatteryMonitor_instance)
        new_battery_monitor();

    int plugged_status = (*env)->GetIntField(env, BatteryMonitor_instance, __plugged_status);
    if (plugged_status == 1){
        return POWER_INPUT_USB_CHARGER;
    } else if (plugged_status == 2){
        return POWER_INPUT_MAIN_CHARGER;
    } else {
        return POWER_INPUT_NONE;
    }
}

bool charging_state(void)
{
    JNIEnv *env = getJavaEnvironment();
    if (env == NULL)
        return false;
    if (!BatteryMonitor_instance)
        new_battery_monitor();

    int is_charging = (*env)->GetIntField(env, BatteryMonitor_instance, __is_charging);

    return is_charging == 1;
}

int _battery_time(void)
{
    JNIEnv *env = getJavaEnvironment();
    if (env == NULL)
        return -1;
    if (!BatteryMonitor_instance)
        new_battery_monitor();

    int level = _battery_level();
    if (level < 0 || charging_state())
        return -1;

    int estimated = (*env)->GetIntField(env, BatteryMonitor_instance,
                                           __battery_time_remaining);
    return estimated > 0 ? estimated : -1;
}
#endif /* INNIOASIS_Y1 */

int android_acquire_wakelock(void)
{
    JNIEnv *env = getJavaEnvironment();
    if (env == NULL || RockboxService_instance == NULL || RockboxService_class == NULL)
        return -1;
    static jmethodID firmware_switch_method = NULL;
    if (firmware_switch_method == NULL) {
        firmware_switch_method = (*env)->GetMethodID(env, RockboxService_class,
                                                      "acquireWakeLock", "()V");
        if (firmware_switch_method == NULL) {
            (*env)->ExceptionClear(env);
            return -1;
        }
    }
    (*env)->CallVoidMethod(env, RockboxService_instance, firmware_switch_method);
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
        return -1;
    }
    return 0;
}

int android_release_wakelock(void)
{
    JNIEnv *env = getJavaEnvironment();
    if (env == NULL || RockboxService_instance == NULL || RockboxService_class == NULL)
        return -1;
    static jmethodID firmware_switch_method = NULL;
    if (firmware_switch_method == NULL) {
        firmware_switch_method = (*env)->GetMethodID(env, RockboxService_class,
                                                      "releaseWakeLock", "()V");
        if (firmware_switch_method == NULL) {
            (*env)->ExceptionClear(env);
            return -1;
        }
    }
    (*env)->CallVoidMethod(env, RockboxService_instance, firmware_switch_method);
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
        return -1;
    }
    return 0;
}
