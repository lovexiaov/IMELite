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

/** Pure, Android-independent calibration math for adaptive touch offsets. */
public class TouchCalibrationMath {
  public static final float MAX_OFFSET_DP = 8f;
  public static final float ALPHA = 0.15f;
  public static final float MIN_GAP_DP = 2f;

  private float mOffsetX;
  private float mOffsetY;
  private int mSamples;
  private final float mMarginPx;
  private final float mMaxOffsetPx;
  private final float mMinGapPx;

  public TouchCalibrationMath(float density) {
    mMarginPx = 0.25f * density;
    mMaxOffsetPx = MAX_OFFSET_DP * density;
    mMinGapPx = MIN_GAP_DP * density;
  }

  public TouchCalibrationMath(float density, float offsetX, float offsetY, int samples) {
    this(density);
    mOffsetX = clamp(offsetX);
    mOffsetY = clamp(offsetY);
    mSamples = samples;
  }

  public float getOffsetX() { return mOffsetX; }
  public float getOffsetY() { return mOffsetY; }
  public int getSampleCount() { return mSamples; }

  /** Learns from one tap that landed in a gap and snapped to a key. */
  public void observeGapTap(float tapX, float tapY,
                            int keyLeft, int keyTop, int keyRight, int keyBottom) {
    float dx = Math.max(0, Math.max(keyLeft - tapX, tapX - keyRight));
    float dy = Math.max(0, Math.max(keyTop - tapY, tapY - keyBottom));
    if (dx < mMinGapPx && dy < mMinGapPx) return;
    // Learn the minimal offset needed to bring the tap just inside the key
    // cap (plus a tiny inward margin), rather than pulling it to the center.
    // This converges to the user's habitual overshoot, not an exaggerated one.
    float targetX = 0f;
    if (tapX < keyLeft) targetX = tapX - keyLeft - mMarginPx;
    else if (tapX >= keyRight) targetX = tapX - keyRight + mMarginPx;
    float targetY = 0f;
    if (tapY < keyTop) targetY = tapY - keyTop - mMarginPx;
    else if (tapY >= keyBottom) targetY = tapY - keyBottom + mMarginPx;
    targetX = clamp(targetX);
    targetY = clamp(targetY);
    if (dx >= dy) mOffsetX = clamp(mOffsetX + ALPHA * (targetX - mOffsetX));
    if (dy >= dx) mOffsetY = clamp(mOffsetY + ALPHA * (targetY - mOffsetY));
    mSamples++;
  }

  public void reset() {
    mOffsetX = 0f;
    mOffsetY = 0f;
    mSamples = 0;
  }

  public float clamp(float v) {
    if (v > mMaxOffsetPx) return mMaxOffsetPx;
    if (v < -mMaxOffsetPx) return -mMaxOffsetPx;
    return v;
  }
}
