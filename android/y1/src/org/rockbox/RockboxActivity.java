/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2010 Thomas Martitz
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

package org.rockbox;

import org.rockbox.Helper.LibLoader;
import org.rockbox.Helper.MediaButtonReceiver;
import android.app.Activity;
import android.app.ProgressDialog;
import android.content.Intent;
import android.content.BroadcastReceiver;
import android.content.IntentFilter;
import android.os.Bundle;
import android.os.Handler;
import android.os.ResultReceiver;
import android.view.Window;
import android.view.WindowManager;
import android.widget.Toast;
import android.content.Context;
import android.util.Log;
import android.app.ActivityManager;
import java.util.List;

public class RockboxActivity extends Activity
{
    /** Called when the activity is first created. */
    @Override
    public void onCreate(Bundle savedInstanceState)
    {
        LibLoader.loadRockboxLibrary(this);
        super.onCreate(savedInstanceState);
        requestWindowFeature(Window.FEATURE_NO_TITLE);
        getWindow().setFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN,
                             WindowManager.LayoutParams.FLAG_FULLSCREEN);
        /* show the splash immediately while the service starts up */
        setContentView(R.layout.main);
        /* Track the display state: PowerManager.isScreenOn() lags behind
         * the actual screen-off transition, which then messes with the
         * timer suspension later */
        IntentFilter screenFilter = new IntentFilter(Intent.ACTION_SCREEN_ON);
        screenFilter.addAction(Intent.ACTION_SCREEN_OFF);
        registerReceiver(screenStateReceiver, screenFilter);
        Intent intent = new Intent(this, RockboxService.class);
        intent.setAction(Intent.ACTION_MAIN);
        intent.putExtra("callback", new ResultReceiver(new Handler(getMainLooper())) {
            private boolean unzip = false;
            private void createProgressDialog()
            {
                loadingdialog = new ProgressDialog(RockboxActivity.this);
                loadingdialog.setMessage(getString(R.string.rockbox_extracting));
                loadingdialog.setProgressStyle(ProgressDialog.STYLE_HORIZONTAL);
                loadingdialog.setIndeterminate(true);
                loadingdialog.setCancelable(false);
                try {
                    loadingdialog.show();
                } catch (Exception e) {
                    loadingdialog = null;
                }
            }

            private void dismissLoadingDialog()
            {
                if (loadingdialog != null)
                {
                    try {
                        loadingdialog.dismiss();
                    } catch (Exception ignored) {
                        // ignore
                    }
                    loadingdialog = null;
                }
            }

            @Override
            protected void onReceiveResult(final int resultCode, final Bundle resultData)
            {
                /* On boot the activity sometimes gets destroyed while the activity 
                 * is still active. This can result in crashes, so ignore those. */
                if (isFinishing() || isDestroyed())
                    return;
                try {
                RockboxFramebuffer fb;
                switch (resultCode) {
                    case RockboxService.RESULT_INVOKING_MAIN:
                        dismissLoadingDialog();
                        fb = new RockboxFramebuffer(RockboxActivity.this);
                        setContentView(fb);
                        fb.requestFocus();
                        break;
                    case RockboxService.RESULT_LIB_LOAD_PROGRESS:
                        if (loadingdialog == null)
                            createProgressDialog();
                        if (loadingdialog != null)
                        {
                            loadingdialog.setIndeterminate(false);
                            loadingdialog.setMax(resultData.getInt("max", 100));
                            loadingdialog.setProgress(resultData.getInt("value", 0));
                        }
                        break;
                    case RockboxService.RESULT_LIB_LOADED:
                        unzip = resultData.getBoolean("unzip");
                        break;
                    case RockboxService.RESULT_SERVICE_RUNNING:
                        if (!unzip) /* defer to RESULT_INVOKING_MAIN */
                        {
                            fb = new RockboxFramebuffer(RockboxActivity.this);
                            setContentView(fb);
                            fb.requestFocus();
                        }
                        setServiceActivity(true);
                        break;
                    case RockboxService.RESULT_ERROR_OCCURED:
                        Toast.makeText(RockboxActivity.this, resultData.getString("error"), Toast.LENGTH_LONG);
                        break;
                    case RockboxService.RESULT_ROCKBOX_EXIT:
                        finish();
                        break;
                }
                } catch (Exception e) {
                    Log.e("RockboxActivity", "ignoring service result " + resultCode
                            + " on a dead activity instance", e);
                }
            }
        });
        startService(intent);
    }

    private void setServiceActivity(boolean set)
    {
        RockboxService s = RockboxService.getInstance();
        if (s != null)
            s.setActivity(set ? this : null);
    }

    private boolean keyLockWasActive = false;

    private ProgressDialog loadingdialog;

    public void onResume()
    {
        super.onResume();
        /* only attach a fresh framebuffer when rockbox is already running,
         * during startup keep the splash layout until the service reports
         * ready and attaches the framebuffer itself */
        if (RockboxService.getInstance() != null
            && RockboxService.getInstance().isRockboxRunning())
        {
            RockboxFramebuffer fb = new RockboxFramebuffer(this);
            setContentView(fb);
            fb.requestFocus();
        }
        setVisible(true);
        setServiceActivity(true);
        /* only disable key lock if it wasn't active before the screen went off */
        keyLock(keyLockWasActive);
        /* continue timers */
        autoPoweroffSuspend(false);
        /* a button pressed while the screen was off may never have gotten
         * its ACTION_UP delivered -> release everything to avoid stuck keys */
        RockboxFramebuffer.resetButtonState();
    }

    /* this is also called when the backlight goes off,
     * which is nice
     */
    @Override
    protected void onPause()
    {
        super.onPause();
        /* this will cause the framebuffer's Surface to be destroyed, enabling
         * us to disable drawing */
        setVisible(false);
        keyLockWasActive = isKeyLocked();
        keyLock(true);
    }

    @Override
    protected void onStop()
    {
        super.onStop();
        setServiceActivity(false);
    }

    @Override
    protected void onDestroy()
    {
        super.onDestroy();
        unregisterReceiver(screenStateReceiver);
        setServiceActivity(false);
        /* the dialog's window is removed together with the activity, so a later
         * dismiss() would throw errors */
        try {
            if (loadingdialog != null && loadingdialog.isShowing())
                loadingdialog.dismiss();
        } catch (Exception ignored) {
        }
        loadingdialog = null;
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);

        if (hasFocus) {
            focusHandler.removeCallbacks(suspendCheck);
            MediaButtonReceiver.setDpadMode(0);
            autoPoweroffSuspend(false);
            RockboxFramebuffer.resetButtonState();
            Log.d("RockboxActivity", "back in Rockbox, disable dpad mode");
        } else {
            /* Only suspend when the screen is on and the foreground app is
             * not Rockbox. With the screen off, and in Rockbox the timers
             * keep running (see suspendCheck) */
            focusHandler.removeCallbacks(suspendCheck);
            focusHandler.postDelayed(suspendCheck, 500);
        }
    }

    /* get display state from ACTION_SCREEN_ON/OFF broadcasts */
    private boolean screenOn = true;
    private final BroadcastReceiver screenStateReceiver = new BroadcastReceiver() {
        @Override
        public void onReceive(Context context, Intent intent) {
            String action = intent.getAction();
            if (Intent.ACTION_SCREEN_ON.equals(action))
                screenOn = true;
            else if (Intent.ACTION_SCREEN_OFF.equals(action))
                screenOn = false;
        }
    };

    private final Handler focusHandler = new Handler();
    private final Runnable suspendCheck = new Runnable() {
        public void run() {
            if (hasWindowFocus())
                return; /* back in Rockbox, timers run again */
            if (!screenOn)
                return; /* screen off: Rockbox is still in front, timers run */
            String foregroundPackage = getForegroundPackageName(RockboxActivity.this);
            if (foregroundPackage.equals(getPackageName()))
                return; /* focus lost inside Rockbox (e.g. startup surface swap) */
            MediaButtonReceiver.setDpadMode(1); // android menus etc.
            /* Suspend timers while another app is in front */
            autoPoweroffSuspend(true);
        }
    };

    private String getForegroundPackageName(Context context) {
        ActivityManager am = (ActivityManager) context.getSystemService(Context.ACTIVITY_SERVICE);

        try {
            List<ActivityManager.RunningTaskInfo> tasks = am.getRunningTasks(1);
            if (tasks != null && !tasks.isEmpty()) {
                return tasks.get(0).baseActivity.getPackageName();
            }
        } catch (Exception e) {
            Log.e("RockboxActivity", "Error getting foreground package", e);
        }

        return "unknown";
    }

    /* call native method to trigger key lock */
    public native static void keyLock(boolean keyLock);

    public native static boolean isKeyLocked();

    public native static void autoPoweroffSuspend(boolean suspend);

}
