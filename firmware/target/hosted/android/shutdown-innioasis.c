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

#include <jni.h>
#include <stddef.h>
#include "config.h"
#define _SYSTEM_WITH_JNI /* for getJavaEnvironment */
#include "system.h"

#ifdef INNIOASIS_Y1
extern jclass RockboxService_class;
extern jobject RockboxService_instance;

int android_shutdown_device(int show_dialog)
{
    /* called from sys_poweroff() on the power thread, so use the current
     * thread's env, not the rockbox main thread's env */
    JNIEnv *env = getJavaEnvironment();
    if (env == NULL || RockboxService_instance == NULL) {
        return -1;
    }
    static jmethodID shutdown_method = NULL;
    if (shutdown_method == NULL) {
        shutdown_method = (*env)->GetMethodID(env, RockboxService_class, "shutdownDevice", "(I)V");
        if (shutdown_method == NULL) {
            (*env)->ExceptionClear(env);
            return -1;
        }
    }
    (*env)->CallVoidMethod(env, RockboxService_instance, shutdown_method, show_dialog);
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
        return -1;
    }
    return 0;
}
#endif
