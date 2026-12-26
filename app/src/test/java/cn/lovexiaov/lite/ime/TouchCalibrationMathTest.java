package cn.lovexiaov.lite.ime;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertTrue;

import cn.lovexiaov.lite.ime.ui.TouchCalibrationMath;
import org.junit.Test;

public class TouchCalibrationMathTest {
  @Test public void convergesTowardHabitualOffsetAndIsBounded() {
    TouchCalibrationMath m = new TouchCalibrationMath(1f);
    // Key cap [100,160] x [100,190], center (130,145).
    // User habitually taps +6px right, +5px down of center (in the gap).
    for (int i = 0; i < 40; i++) {
      m.observeGapTap(166f, 196f, 100, 100, 160, 190);
    }
    assertEquals(40, m.getSampleCount());
    assertTrue("offsetX should converge near 6", Math.abs(m.getOffsetX() - 6f) < 0.3f);
    assertTrue("offsetY should converge near 5", Math.abs(m.getOffsetY() - 6.25f) < 0.3f);
    // Applying the offset brings the tap back inside the key rectangle.
    float correctedX = 166f - m.getOffsetX();
    float correctedY = 196f - m.getOffsetY();
    assertTrue(correctedX >= 100 && correctedX < 160);
    assertTrue(correctedY >= 100 && correctedY < 190);
  }

  @Test public void offsetIsClampedTo8dp() {
    TouchCalibrationMath m = new TouchCalibrationMath(1f);
    for (int i = 0; i < 100; i++) {
      m.observeGapTap(500f, 145f, 100, 100, 160, 190);
    }
    assertEquals(TouchCalibrationMath.MAX_OFFSET_DP, m.getOffsetX(), 0.001f);
    assertEquals(0f, m.getOffsetY(), 0.001f);
  }

  @Test public void ignoresTapsInsideKeyCap() {
    TouchCalibrationMath m = new TouchCalibrationMath(1f);
    m.observeGapTap(130f, 145f, 100, 100, 160, 190);
    assertEquals(0, m.getSampleCount());
    assertEquals(0f, m.getOffsetX(), 0.001f);
    m.reset();
    assertEquals(0, m.getSampleCount());
  }
}
