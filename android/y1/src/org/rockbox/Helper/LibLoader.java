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
