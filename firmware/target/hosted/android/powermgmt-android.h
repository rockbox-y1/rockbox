/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * This file is dedicated to the public domain under CC0 1.0 Universal:
 * https://creativecommons.org/publicdomain/zero/1.0/
 *
 ****************************************************************************/

#ifndef POWERMGMT_ANDROID_H
#define POWERMGMT_ANDROID_H

#include <stdbool.h>

int android_acquire_wakelock(void);
int android_release_wakelock(void);

bool android_screen_is_on(void);

#endif /* POWERMGMT_ANDROID_H */
