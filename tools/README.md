# 离线评测工具

## 语料候选命中率

```bash
c++ -std=c++11 -I/tmp/stub -Iapp/src/main/jni/include \
  tools/corpus_eval.cpp app/src/main/jni/share/*.cpp -o /tmp/corpus_eval
/tmp/corpus_eval
```

需要可编译的 `android/log.h` 桩（仅用于宿主评测，不参与 APK 构建）。
评测覆盖 39 组多音字与日常词，输出 Top-1 / Top-3 命中率。

## 快速连打稳定性压测（720×1280）

```bash
python3 tools/ime_stability.py
```

脚本从已核验的 IMELite 坐标表（`KEY_COORDS`）通过 `adb shell input tap` 快速输入 8 个常用词，再做 200 次 10ms 间隔随机点击；每步断言默认输入法与 IME 窗口归属，统计键盘白色键帽占比和 FATAL EXCEPTION 次数。首次运行前请确保已在 plaintext 输入框聚焦 IMELite。
