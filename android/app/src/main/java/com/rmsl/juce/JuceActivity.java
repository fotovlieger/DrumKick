/*
  ==============================================================================

   This file is part of the JUCE framework.
   Copyright (c) Raw Material Software Limited

   JUCE is an open source framework subject to commercial or open source
   licensing.

   By downloading, installing, or using the JUCE framework, or combining the
   JUCE framework with any other source code, object code, image or binary file
   distributed with it, you agree to be bound by the terms of any applicable
   licence agreement with Raw Material Software Limited.

   JUCE End User Licence Agreement: https://juce.com/legal/juce-8-licence/
   JUCE Privacy Policy: https://juce.com/juce-privacy-policy
   JUCE Website Terms of Service: https://juce.com/juce-website-terms-of-service/

   Or:

   You may also use this code under the terms of the AGPLv3:
   https://www.gnu.org/licenses/agpl-3.0.en.html

   THE JUCE FRAMEWORK IS PROVIDED "AS IS" WITHOUT ANY WARRANTY, AND ALL
   WARRANTIES, WHETHER EXPRESSED OR IMPLIED, INCLUDING WARRANTY OF
   MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE, ARE DISCLAIMED.

  ==============================================================================
*/

package com.rmsl.juce;

import static android.view.View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN;
import static android.view.View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION;
import static android.view.View.SYSTEM_UI_FLAG_LAYOUT_STABLE;

import android.app.Activity;
import android.os.Build;
import android.os.Bundle;
import android.view.Display;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;

//==============================================================================
public class JuceActivity   extends Activity
{
    @SuppressWarnings ("deprecation")
    private void initEdgeToEdge()
    {
        if (Build.VERSION.SDK_INT < 35)
        {
            View decorView = getWindow().getDecorView();

            final int flags = Build.VERSION.SDK_INT < 30
                    ? (  SYSTEM_UI_FLAG_LAYOUT_STABLE
                       | SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                       | SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN)
                    : 0;

            decorView.setSystemUiVisibility (decorView.getSystemUiVisibility() | flags);
        }

        if (30 <= Build.VERSION.SDK_INT)
            getWindow().setDecorFitsSystemWindows (false);

        if (29 <= Build.VERSION.SDK_INT)
        {
            if (Build.VERSION.SDK_INT < 35)
                getWindow().setStatusBarContrastEnforced (false);

            getWindow().setNavigationBarContrastEnforced (false);
        }
    }

    @SuppressWarnings ("deprecation")
    private void applyImmersiveMode()
    {
        Window window = getWindow();
        window.addFlags (WindowManager.LayoutParams.FLAG_FULLSCREEN);

        View decorView = window.getDecorView();

        if (Build.VERSION.SDK_INT >= 30)
        {
            WindowInsetsController controller = decorView.getWindowInsetsController();

            if (controller != null)
            {
                controller.setSystemBarsBehavior (WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
                controller.hide (WindowInsets.Type.systemBars());
            }
        }

        decorView.setSystemUiVisibility (
              View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
            | View.SYSTEM_UI_FLAG_FULLSCREEN
            | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
            | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
            | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
            | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN);
    }

    @SuppressWarnings ("deprecation")
    private void requestHighestRefreshRate()
    {
        if (Build.VERSION.SDK_INT < 30)
            return;

        try
        {
            Display display = getWindowManager().getDefaultDisplay();
            Display.Mode bestMode = null;

            for (Display.Mode mode : display.getSupportedModes())
                if (bestMode == null || mode.getRefreshRate() > bestMode.getRefreshRate())
                    bestMode = mode;

            if (bestMode != null)
            {
                WindowManager.LayoutParams params = getWindow().getAttributes();
                params.preferredRefreshRate = bestMode.getRefreshRate();
                params.preferredDisplayModeId = bestMode.getModeId();
                getWindow().setAttributes (params);
            }
        }
        catch (Exception ignored)
        {
        }
    }

    @Override
    protected void onCreate (Bundle savedInstanceState)
    {
        initEdgeToEdge();

        super.onCreate (savedInstanceState);

        applyImmersiveMode();
        getWindow().getDecorView().post (this::applyImmersiveMode);
        requestHighestRefreshRate();
    }

    @Override
    protected void onResume()
    {
        super.onResume();
        applyImmersiveMode();
    }

    @Override
    public void onWindowFocusChanged (boolean hasFocus)
    {
        super.onWindowFocusChanged (hasFocus);

        if (hasFocus)
            applyImmersiveMode();
    }
}
