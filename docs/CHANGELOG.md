# 变更记录

版本号从 **0.0.1** 重新开始。此前开发期的版本号（0.1.0 … 1.0.0）已作废，
不与本文档中的编号接续；下面的条目只记录 0.0.x 系列。

## 0.0.1 — 第一个 0.0.x 版本

本版包含的开发期成果（此前版本的改动都并入这里，不再逐条编号）：

**运行环境**
- android32/dcr32 AArch32 运行时（libnx32 + Mesa 32 位 nouveau），64 位 launcher NRO + 32 位游戏程序。
- 引擎：`libsandstorm2.so` 1.0.5（7931887 字节）与 1.0.0（6394280 字节）两版都可运行。
- 图形：nouveau / NV120 / Mesa 20.1，1280×720 或 1920×1080，60 fps。
- 音频：audout 48 kHz 立体声，引擎的 ogg 配乐与音效由移植层混音。

**输入**
- 物理输入模式：每帧设 `m_isSlideUp = 0`（Xperia Play 滑盖合上），引擎因此实现 key-down 并隐藏触屏摇杆/开火按钮。
- 按键：ZR 开火、ZL 瞄准、A 蹲下、Y 换弹（Vita 方块键 99）、L 换枪、R 手雷、+ 暂停、− 选择、十字键方向。
- 右摇杆转视角（合成触摸）；左摇杆在 1.0.0 上走方向键。
- Flash HUD 按 1024×512 舞台布局（`getWidth/getHeight` 回答舞台尺寸而非屏幕尺寸），修正准星偏移。

**构建与自检**
- 一条命令构建：`./build.sh`（含 NSO/NSP 校验）、`./package.sh`（含打包）。
- 主机端测试：`./tools/run_tests.sh`（JNI 参数解析、音频混音、按键引用计数）。
- 工具：`tools/hud_dump.py`（HUD 控件坐标）、`tools/elf2nso32.py`（32 位 NSO 转换）、`tools/check_*.py`。

**已知未完成**
- 开场动画（`data/intro/logo.mp4`，25.7 MB）不播放：引擎的视频播放器需要 Java 侧 MediaPlayer 与 H.264 解码，尚未实现。
- HUD 在部分情况下仍有布局/缩放偏差，正在定位。
