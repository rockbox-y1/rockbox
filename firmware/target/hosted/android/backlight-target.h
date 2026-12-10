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

#ifndef BACKLIGHT_TARGET_INNIOASIS_H
#define BACKLIGHT_TARGET_INNIOASIS_H

/* Set Android brightness to a specific percentage (0-100) */
/* int android_brightness_set_percent(int percent); */

/* Get current Android brightness as percentage (0-100) */
int android_brightness_get_percent(void);

bool backlight_hw_init(void);
void backlight_hw_on(void);
void backlight_hw_off(void);
void backlight_hw_brightness(int brightness);

#endif /* BACKLIGHT_TARGET_INNIOASIS_H */
