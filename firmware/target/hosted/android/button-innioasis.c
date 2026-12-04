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
#define _SYSTEM_WITH_JNI
#include <stdbool.h>
#include <stdio.h>
#include "button.h"
#include "buttonmap.h"
#include "config.h"
#include "kernel.h"
#include "system.h"
#include "touchscreen.h"
#include "powermgmt.h"
#include "android_keyevents.h"
#include "settings.h"
#include "action.h"
#include "debug.h"

extern JNIEnv *env_ptr;
extern jclass  RockboxService_class;
extern jobject RockboxService_instance;

static int last_y, last_x;
static int last_btns;

static enum {
    STATE_UNKNOWN,
    STATE_UP,
    STATE_DOWN,
} last_touch_state = STATE_UNKNOWN;

/*
 * this notifies us in an interrupt-like fashion whether the user just
 * began or stopped the touch action + where (pixel coordinates) */
JNIEXPORT void JNICALL
Java_org_rockbox_RockboxFramebuffer_touchHandler(JNIEnv*env, jobject this,
                                                 jboolean down, jint x, jint y)
{
    (void)env;
    (void)this;

    if (down)
        last_touch_state = STATE_DOWN;
    else
        last_touch_state = STATE_UP;

    last_x = x;
    last_y = y;
}

#ifdef INNIOASIS_Y1
#include <pthread.h>

extern volatile long current_tick;

/* Forward declaration for vibration function */
JNIEXPORT void JNICALL
Java_org_rockbox_RockboxFramebuffer_triggerVibrationNative(JNIEnv *env, jclass class,
        jint baseDuration, jint boostDuration, jboolean immediate);

static long last_wheel_press_time = 0;
static int wheel_press_count = 0;

/* wheel has 8 button presses per rotation = 45° per press
 * velocity is derived from the time between wheel presses and passed to
 * button_apply_acceleration() in the button event data:
 * - [31] use acceleration
 * - [30:24] post count
 * - [23:0] velocity (deg/sec) */
#define WHEEL_DEGREES_PER_PRESS 45
static long last_wheel_event_tick = 0;
static unsigned int wheel_velocity = 0;
static int last_wheel_direction = 0;
static intptr_t last_wheel_data = 0;

/* send synthetic buttons after certain thresholds */
#define Y1_CENTER_SCREENOFF_TICKS  (1 * HZ)   /* 1 s: screen off */
#define Y1_CENTER_SHUTDOWN_TICKS   (5 * HZ)   /* 5 s: shutdown */
static long center_down_tick = 0;
static bool center_screenoff_sent = false;
static bool center_shutdown_sent = false;
/* set when screen was put turned off via center button */
static bool screen_off_active = false;

static unsigned int wheel_accel_data(unsigned int button)
{
    long now = current_tick;
    long dt = now - last_wheel_event_tick;
    last_wheel_event_tick = now;

    int direction = (button == BUTTON_SCROLL_FWD) ? 1 : -1;

    unsigned int v = 0;
    /* direction changes and pauses reset acceleration */
    if (direction != last_wheel_direction || dt > HZ / 4)
        wheel_velocity = 0;
    last_wheel_direction = direction;
    if (dt > 0)
    {
        /* degrees/sec */
        v = (unsigned int)(WHEEL_DEGREES_PER_PRESS * HZ / dt);
        if (v > 0xffffff)
            v = 0xffffff;
    }

    /* smooth the velocity like other clickwheel drivers do */
    wheel_velocity = (15 * wheel_velocity + v) / 16;
    if (wheel_velocity > 0xffffff)
        wheel_velocity = 0xffffff;

    /* pack it into the correct format */
    return (1u << 31) | (1u << 24) | wheel_velocity;
}

/* Trigger vibration for the wheel scroll buttons with adaptive intensity.
 * We shorten the vibration time with higher scroll speeds, this way it
 * still feels like distinct haptic feedback per scroll step instead of
 * bleeding together.
 * KEYCODE_MEDIA_PLAY/KEYCODE_MEDIA_PAUSE are workarounds to make Android
 * deliver these buttons even when the screen is off (for a while). */
static void y1_wheel_haptic_feedback(JNIEnv *env, jclass class, jint keycode,
                                     bool trigger)
{
    if (!trigger || (keycode != KEYCODE_MEDIA_PLAY && keycode != KEYCODE_MEDIA_PAUSE)
        || global_settings.vibration_intensity <= 0)
        return;

    long current_time = current_tick;
    long time_since_last_press = current_time - last_wheel_press_time;

    /* track button press frequency */
    if (time_since_last_press < HZ/4) /* within 1/4 second of last press */
        wheel_press_count++;
    else
        wheel_press_count = 1; /* reset counter if more than 1/4 second passed */

    last_wheel_press_time = current_time;

    /* adaptive boost based on press frequency to simulate haptic feedback */
    int boost_duration = 0;
    if (wheel_press_count < 3)
        boost_duration = 20;
    else if (wheel_press_count < 7)
        boost_duration = 8;
    else if (wheel_press_count < 15)
        boost_duration = 2;

    /* immediate = true for intensity 1-3, false otherwise (feels better
     * with haptic engine mods) */
    int intensity = global_settings.vibration_intensity;
    jboolean immediate = (intensity <= 3) ? JNI_TRUE : JNI_FALSE;
    Java_org_rockbox_RockboxFramebuffer_triggerVibrationNative(env, class,
            intensity, boost_duration, immediate);
}

/*
 * this writes in an interrupt-like fashion the button events that the user
 * generated by pressing/releasing them to a variable */
/* Mirror of the debounce filter in button_read in firmware/drivers/button.c */
static int drv_last_read = 0;
static int drv_lastbtn = 0;
static pthread_mutex_t btn_mutex = PTHREAD_MUTEX_INITIALIZER;

/* Android can lose the BUTTON UP of a key when several keys are held at once (causing
 * "sticky" keys. While a key is held, Android keeps sending repeat events, so if
 * no press/repeat has arrived for this long, any button (unless center) in last_btns
 * is stuck and gets cleared (debounce then posts the release event) */
#define Y1_STUCK_TIMEOUT_TICKS (2 * HZ)
static long last_input_tick = 0;

JNIEXPORT bool JNICALL
Java_org_rockbox_RockboxFramebuffer_buttonHandler(JNIEnv*env, jclass class,
                                                  jint keycode, jboolean state)
{
    (void)env;
    (void)class;

    unsigned button = 0;

    /* haptic feedback for the wheel scroll buttons */
    y1_wheel_haptic_feedback(env, class, keycode, state != 0);

    button = multimedia_to_button((int)keycode);
    if (!button)
        button = dpad_to_button((int)keycode);

    if (!button)
    {
        button = key_to_button(keycode);
    }

    if (button == BUTTON_NONE)
    {
        last_btns = button;
        return false;
    }

    pthread_mutex_lock(&btn_mutex);
    if (!state)
    {
        if (button == BUTTON_SELECT)
        {
            if (center_down_tick && center_screenoff_sent && !center_shutdown_sent)
            {
                /* long center is below shutdown threshold -> screen off */
                pthread_mutex_unlock(&btn_mutex);
                wait_rockbox_ready();
                reset_poweroff_timer();
                button_queue_post(BUTTON_Y1_SCREENOFF, 0);
                pthread_mutex_lock(&btn_mutex);
            }
            center_down_tick = 0;
            center_screenoff_sent = false;
            center_shutdown_sent = false;
        }
        if (last_btns & button)
        {
            if (!(drv_lastbtn & button))
            {
                /* button presses from android can happen too fast for the debounce
                 * and can get lost, so let's post press+release directly in those cases */
                pthread_mutex_unlock(&btn_mutex);
                wait_rockbox_ready();
                reset_poweroff_timer();
                button_queue_post(button, last_wheel_data);
                button_queue_post(button | BUTTON_REL, last_wheel_data);
                pthread_mutex_lock(&btn_mutex);
            }
            last_btns &= (~button);
        }
    } else {
        last_btns |= button;
        last_input_tick = current_tick;
        if (button == BUTTON_SCROLL_BACK || button == BUTTON_SCROLL_FWD)
            last_wheel_data = wheel_accel_data(button);
        if (button == BUTTON_SELECT)
        {
            if (screen_off_active)
            {
                screen_off_active = false;
                center_down_tick = 0;
            }
            else
            {
                center_down_tick = current_tick;
            }
            center_screenoff_sent = false;
            center_shutdown_sent = false;
        }
        else
        {
            screen_off_active = false;
        }
    }
    pthread_mutex_unlock(&btn_mutex);

    return true;
}

JNIEXPORT void JNICALL
Java_org_rockbox_RockboxFramebuffer_buttonReset(JNIEnv*env, jclass class)
{
    (void)env;
    (void)class;

    pthread_mutex_lock(&btn_mutex);
    last_btns = 0;
    drv_last_read = 0;
    drv_lastbtn = 0;
    center_down_tick = 0;
    center_screenoff_sent = false;
    center_shutdown_sent = false;
    last_input_tick = 0;
    pthread_mutex_unlock(&btn_mutex);
}

/*
 * Trigger vibration for button feedback
 */
JNIEXPORT void JNICALL
Java_org_rockbox_RockboxFramebuffer_triggerVibrationNative(JNIEnv *env, jclass class,
        jint baseDuration, jint boostDuration, jboolean immediate)
{
    (void)class;


    /* Call the Java method to trigger vibration with base duration and boost */
    if (env && RockboxService_instance) {
        jclass framebuffer_class = (*env)->FindClass(env, "org/rockbox/RockboxFramebuffer");
        if (framebuffer_class) {
            jmethodID trigger_vibration_method = (*env)->GetStaticMethodID(env, framebuffer_class,
                "triggerVibration", "(Landroid/content/Context;IIZ)V");
            if (trigger_vibration_method) {
                (*env)->CallStaticVoidMethod(env, framebuffer_class,
                        trigger_vibration_method, RockboxService_instance,
                        baseDuration, boostDuration, immediate);
                /* Clear any JNI exceptions that might have occurred */
                if ((*env)->ExceptionCheck(env)) {
                    DEBUGF("JNI exception in triggerVibrationNative: vibration failed\n");
                    (*env)->ExceptionDescribe(env);
                    (*env)->ExceptionClear(env);
                }
            } else {
                DEBUGF("JNI: triggerVibration method not found\n");
                (*env)->ExceptionClear(env);
            }
        } else {
            DEBUGF("JNI: RockboxFramebuffer class not found for vibration\n");
            (*env)->ExceptionClear(env);
        }
    }
}

/* lets Java know whether BACK is currently handed to the host (main menu),
 * so it can translate a long-press of BACK into MENU for the quickscreen */
JNIEXPORT jboolean JNICALL
Java_org_rockbox_RockboxFramebuffer_isBackButtonIgnored(JNIEnv *env, jclass class)
{
    (void)env;
    (void)class;
    return android_back_button_ignored() ? JNI_TRUE : JNI_FALSE;
}

static void y1_call_framebuffer_static(const char *method)
{
    JNIEnv *env = getJavaEnvironment();
    if (env == NULL)
        return;
    jclass cls = (*env)->FindClass(env, "org/rockbox/RockboxFramebuffer");
    if (!cls)
    {
        (*env)->ExceptionClear(env);
        return;
    }
    jmethodID m = (*env)->GetStaticMethodID(env, cls, method, "()V");
    if (m)
        (*env)->CallStaticVoidMethod(env, cls, m);
    else
        (*env)->ExceptionClear(env);
    (*env)->DeleteLocalRef(env, cls);
}

void y1_screen_off(void)
{
    pthread_mutex_lock(&btn_mutex);
    screen_off_active = true;
    pthread_mutex_unlock(&btn_mutex);
    y1_call_framebuffer_static("screenOff");
}

/* methods to trigger key lock from Java */
JNIEXPORT void JNICALL
Java_org_rockbox_RockboxActivity_keyLock(JNIEnv *env, jclass class, jboolean state)
{
    (void)env;
    (void)class;

    do_key_lock(state);
}

JNIEXPORT jboolean JNICALL
Java_org_rockbox_RockboxActivity_isKeyLocked(JNIEnv *env, jclass class)
{
    (void)env;
    (void)class;

    return is_keys_locked() ? JNI_TRUE : JNI_FALSE;
}

/* The Rockbox left (true) or came back (false) */
JNIEXPORT void JNICALL
Java_org_rockbox_RockboxActivity_autoPoweroffSuspend(JNIEnv *env, jclass class, jboolean suspend)
{
    (void)env;
    (void)class;

    set_auto_poweroff_suspended(suspend);
}

/*
 * this handles repeat events from Android's key repeat system
 */
JNIEXPORT bool JNICALL
Java_org_rockbox_RockboxFramebuffer_buttonHandlerRepeat(JNIEnv*env, jclass class,
                                                        jint keycode)
{
    (void)env;
    (void)class;

    unsigned button = 0;

    /* haptic feedback for the wheel scroll buttons */
    y1_wheel_haptic_feedback(env, class, keycode, true);

    /* For other keys, use the normal conversion */
    button = multimedia_to_button((int)keycode);
    if (!button)
        button = dpad_to_button((int)keycode);
    if (!button)
        button = key_to_button(keycode);
    if (button && button != BUTTON_NONE)
    {
        /* ignore center repeats here */
        if (button == BUTTON_SELECT && (center_screenoff_sent || center_shutdown_sent))
            return true;

        pthread_mutex_lock(&btn_mutex);
        last_input_tick = current_tick;
        intptr_t data = 0;
        if (button == BUTTON_SCROLL_BACK || button == BUTTON_SCROLL_FWD)
            data = (intptr_t)wheel_accel_data(button);
        pthread_mutex_unlock(&btn_mutex);

        /* Post the repeat event */
        wait_rockbox_ready();
        reset_poweroff_timer();
        button_queue_post(button | BUTTON_REPEAT, data);
        return true;
    }

    return false;
}

/* JNI method to force a full framebuffer redraw from Java */
JNIEXPORT void JNICALL
Java_org_rockbox_RockboxFramebuffer_forceFullRedraw(JNIEnv* env, jobject thiz)
{
    (void)env;
    (void)thiz;
    button_queue_post(BUTTON_REDRAW, 0);
}

int button_read_device(int *data)
{
    pthread_mutex_lock(&btn_mutex);
    /* watchdog for lost ACTION_UP events (see last_input_tick) */
    if ((last_btns & ~BUTTON_SELECT) &&
        current_tick - last_input_tick > Y1_STUCK_TIMEOUT_TICKS)
    {
        last_btns &= BUTTON_SELECT;
    }
    int btn = last_btns;

    /* forward wheel velocity to the button code so events posted
     * from here carry acceleration data */
    *data = (int)last_wheel_data;

    /* update the debounce mirror (see buttonHandler) */
    int retval = (btn != drv_last_read) ? drv_lastbtn : btn;
    drv_last_read = btn;
    drv_lastbtn = retval & ~(BUTTON_REL | BUTTON_REPEAT);

    /* long center press: post the synthetic buttons once per hold */
    if (center_down_tick)
    {
        long held = current_tick - center_down_tick;
        if (held >= Y1_CENTER_SHUTDOWN_TICKS && !center_shutdown_sent)
        {
            if (button_queue_try_post(BUTTON_Y1_SHUTDOWN, 0))
            {
                center_shutdown_sent = true;
                center_screenoff_sent = true;
                btn &= ~BUTTON_SELECT;
                last_btns &= ~BUTTON_SELECT;
            }
        }
        else if (held >= Y1_CENTER_SCREENOFF_TICKS && !center_screenoff_sent)
        {
            /* shutdown pending */
            center_screenoff_sent = true;
        }
    }

    pthread_mutex_unlock(&btn_mutex);
    return btn;
}
#else
/*
 * this writes in an interrupt-like fashion the button events that the user
 * generated by pressing/releasing them to a variable */
JNIEXPORT bool JNICALL
Java_org_rockbox_RockboxFramebuffer_buttonHandler(JNIEnv*env, jclass class,
                                                  jint keycode, jboolean state)
{
    (void)env;
    (void)class;

    unsigned button = 0;

    if (!state)
    {
        button = multimedia_to_button((int)keycode);
        if (!button)
            button = dpad_to_button((int)keycode);
        if (button)
        {
            /* ensure button_queue can be safely posted to */
            wait_rockbox_ready();
            reset_poweroff_timer();
            button_queue_post(button, 0);
            return true;
        }
    }

    if (!button)
    {
        button = key_to_button(keycode);
    }

    if (button == BUTTON_NONE)
    {
        last_btns = button;
        return false;
    }

    if (state)
    {
        last_btns |= button;
    }
    else
    {
        last_btns &= (~button);
        return false;
    }

    return true;
}

int button_read_device(int *data)
{
    int btn = last_btns;
    /* Get grid button/coordinates based on the current touchscreen mode
     *
     * Caveat: the caller seemingly depends on *data always being filled with
     *         the last known touchscreen position, so always call
     *         touchscreen_to_pixels() */
    int touch = touchscreen_to_pixels(last_x, last_y, data);

    if (last_touch_state == STATE_DOWN)
        btn |= touch;

    return btn;
}
#endif

void button_init_device(void)
{
    if (env_ptr) {
        jclass class = (*env_ptr)->FindClass(env_ptr, "org/rockbox/monitors/HeadphoneMonitor");
        if (class == NULL) {
            (*env_ptr)->ExceptionClear(env_ptr);
        } else {
            jmethodID constructor = (*env_ptr)->GetMethodID(env_ptr, class,
                                                        "<init>",
                                                        "(Landroid/content/Context;)V");
            if (constructor != NULL) {
                (*env_ptr)->NewObject(env_ptr, class,
                                      constructor,
                                      RockboxService_instance);
            }
            if ((*env_ptr)->ExceptionCheck(env_ptr))
                (*env_ptr)->ExceptionClear(env_ptr);
            (*env_ptr)->DeleteLocalRef(env_ptr, class);
        }
    }
    /* when reaching this point, rockbox can be considered ready because the
     * input system (button.c) is initialized. This implies the kernel and threading
     * is up and running */
    set_rockbox_ready();
}

void touchscreen_enable_device(bool en)
{
    (void)en; /* FIXME: do something smart */
}

static int hp_state;
JNIEXPORT void JNICALL
Java_org_rockbox_monitors_HeadphoneMonitor_postHpStateChanged(JNIEnv *env,
                                                            jobject this,
                                                            jint state)
{
    (void)env; (void)this;
    hp_state = state;
}
/* Tell if anything is in the jack.
 *
 * since this is called from the tick task, which isn't attached to
 * the dalvik VM, it's not permitted to make JNI calls (therefore
 * we need the above callback) */
bool headphones_inserted(void)
{
    /* 0 is disconnected, 1 and 2 are connected */
    return (hp_state == 0) ? false : true;
}
