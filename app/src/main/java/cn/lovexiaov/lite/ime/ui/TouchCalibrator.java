/*
 * Copyright (C) 2026 The Android Pinyin IME contributors
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

package cn.lovexiaov.lite.ime.ui;

import android.content.Context;
import android.content.SharedPreferences;
import android.preference.PreferenceManager;
import cn.lovexiaov.lite.ime.setting.Settings;

/**
 * Local, privacy-free adaptive offset for touch typing.
 *
 * <p>When a tap lands outside a key cap but snaps to the nearest key, the
 * difference between the tap and that key's center reveals the user's habitual
 * finger offset. A bounded sliding-window mean is persisted and subtracted
 * from subsequent taps so they land closer to the intended key. No raw touch
 * coordinates or typed content are ever stored.
 */
public class TouchCalibrator {
  private static final String PREF_NAME = "touch_calibration";
  private static final String KEY_OFFSET_X = "offset_x";
  private static final String KEY_OFFSET_Y = "offset_y";
  private static final String KEY_SAMPLES = "samples";

  private final SharedPreferences mPrefs;
  private final TouchCalibrationMath mMath;
  private boolean mEnabled;

  public TouchCalibrator(Context context) {
    float density = context.getResources().getDisplayMetrics().density;
    mPrefs = context.getApplicationContext().getSharedPreferences(PREF_NAME, Context.MODE_PRIVATE);
    mMath = new TouchCalibrationMath(density,
        mPrefs.getFloat(KEY_OFFSET_X, 0f), mPrefs.getFloat(KEY_OFFSET_Y, 0f),
        mPrefs.getInt(KEY_SAMPLES, 0));
    mEnabled = PreferenceManager.getDefaultSharedPreferences(context.getApplicationContext())
        .getBoolean(Settings.KEY_TOUCH_CALIBRATION, true);
  }

  public boolean isEnabled() { return mEnabled; }
  public float getOffsetX() { return mEnabled ? mMath.getOffsetX() : 0f; }
  public float getOffsetY() { return mEnabled ? mMath.getOffsetY() : 0f; }
  public int getSampleCount() { return mMath.getSampleCount(); }

  /**
   * Learns from a tap that landed in a gap and snapped to a key.
   *
   * @param tapX tap coordinate in keyboard-core space
   * @param tapY tap coordinate in keyboard-core space
   * @param keyLeft snapped key left
   * @param keyTop snapped key top
   * @param keyRight snapped key right
   * @param keyBottom snapped key bottom
   */
  public void observeGapTap(float tapX, float tapY,
                            int keyLeft, int keyTop, int keyRight, int keyBottom) {
    if (!mEnabled) return;
    int before = mMath.getSampleCount();
    mMath.observeGapTap(tapX, tapY, keyLeft, keyTop, keyRight, keyBottom);
    if (mMath.getSampleCount() != before) {
      mPrefs.edit()
          .putFloat(KEY_OFFSET_X, mMath.getOffsetX())
          .putFloat(KEY_OFFSET_Y, mMath.getOffsetY())
          .putInt(KEY_SAMPLES, mMath.getSampleCount())
          .apply();
    }
  }

  public void reset() {
    mMath.reset();
    mPrefs.edit().clear().apply();
  }
}
