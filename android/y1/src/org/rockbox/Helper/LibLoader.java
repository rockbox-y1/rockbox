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

package org.rockbox.Helper;

import android.content.Context;
import android.util.Log;

public class LibLoader {
    private static final String TAG = "LibLoader";

    /** Load librockbox.so with fallbacks for various paths */
    public static void loadRockboxLibrary(Context ctx) {
        try {
            System.loadLibrary("rockbox");
            return;
        } catch (UnsatisfiedLinkError e) {
            Log.d(TAG, "System.loadLibrary failed, trying explicit paths");
        }
        String[] candidates = {
            ctx.getApplicationInfo().nativeLibraryDir + "/librockbox.so",
            "/system/lib/librockbox.so",
            "/system/lib64/librockbox.so",
            "/vendor/lib/librockbox.so",
        };
        for (String path : candidates) {
            try {
                System.load(path);
                return;
            } catch (UnsatisfiedLinkError e) {
                Log.d(TAG, "failed to load " + path);
            }
        }
        throw new UnsatisfiedLinkError(
                "Couldn't load librockbox.so from any known location");
    }
}
