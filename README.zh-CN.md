# 现代战争 2：黑色飞马 — Nintendo Switch

Gameloft《现代战争 2：黑色飞马》（Android **armeabi-v7a**）在 Nintendo Switch 上的
非官方移植，运行的是游戏自带的 32 位原生引擎——不是模拟器，也没有 Java 虚拟机。

**中文 | [English](README.md)**

```
64 位启动器 NRO  ──安装──▶  32 位游戏程序（ExeFS 覆盖）
     （libnx）                  libnx32 + Mesa 32 位（nouveau）
```

游戏的 `libsandstorm2.so` 以 AArch32 进程运行在主机自身的 32 位执行支持上，下面是
libnx32，图形由 Mesa 20.1 的 nouveau 驱动提供。引擎所依赖的 Java 层由移植层用 C 应答
（按名字匹配的 JNI），正是这一层让引擎的音频、视频播放器和设备查询能够工作。

## 状态

已在 Atmosphère 1.12.1 / 固件 23.0.1、掌机模式、1280×720、60 fps 下测试。

| | |
|---|---|
| 启动、引擎初始化、60 fps | 正常 |
| 图形（nouveau、GLES 2）| 正常 |
| 音频（音乐与音效）| 正常 |
| 菜单与游戏内 HUD | 正常 |
| 触摸屏、虚拟摇杆、按键 | 正常 |
| 开场动画 | 通过 `logo.mjpeg` 工作（见下）；引擎自身没有解码器 |
| 准星位置 | **横向偏移 160 px** —— 成因已完全查清，未修复；见下 |
| 加载卡顿 | 首次加载较慢（Mesa 需要编译 100+ 个着色器）；驱动不报告程序二进制格式，所以只有 GLSL 缓存能帮忙 |

## 准星偏移

1280×720 下瞄准准星画在中心右侧 160 px 处（800 而非 640）。以下全部为实机测得，不是推测。

**成因。** 引擎的 HUD 横向基准是 1024，而屏幕是 1280，它把准星放在这个基准里的
*屏幕宽/2* 处。于是存下来的值是 `640`，绘制时再乘 `1280/1024`：`640 × 1.25 = 800`。
纵向基准就是屏幕高度，所以 `360` 仍是 `360`——这正是只有横向出错的原因。

**为什么显而易见的修法都不行。**

| 方案 | 结果 |
|---|---|
| 上报设计尺寸（1024×600 / 960×540）| Flash 菜单按另一个舞台排版，溢出屏幕 |
| 离屏渲染再放大 | 引擎只往目标里画一帧，之后不再往里面画，但仍以 60 fps 运行（试了六种变体）|
| 改 `1600`/`900` 的 HUD 矩形常量 | 它们在 `.rodata` 里，`so_finalize` 之后只读；改成可写后又发现它们并不驱动布局 |
| 改 `Hud::GetAbsPixelsPositionForReticle` 的比值 | 符号还在，但调用点被内联了，改了也没用 |
| 移动"收到屏幕中心"的控件 | 那其实是不可见的视角/触控区（动画对象为 NULL）；移动它只会弄坏右摇杆，准星纹丝不动 |
| 移动真正的准星控件 | 它每帧被写入 `x = 屏幕宽²/2048`；把它挪回中心会让枪械右移再复位，因为瞄准代码读的就是这个值 |

**已知的准星控件特征。** 每帧被写入 `y = 屏幕高/2`、`x = 屏幕宽²/2048`，带动画对象，
id 为 0。能把它居中的那个值（`屏幕宽/2`）同时也是瞄准代码消费的值，这个结还没解开。

**接手时有用的一点。** 运行时有一个可写阶段（`so_map_writable()` … `so_finalize()`），
期间引擎镜像在最终地址上是可读写的；在那里打下的补丁能存活到封存后的镜像里。上面那个
位置钩子就是这么装上去的。ARM 形式的跳转桩（`ldr pc,[pc,#-4]`）在 Thumb 代码里是非法
指令——必须用 Thumb 形式（`ldr.w pc,[pc,#0]`）。

## 需要什么

* 游戏本体 APK（其 `lib/armeabi-v7a/libsandstorm2.so` 为 6394280 字节（1.0.0，PS Vita
  版本）或 7931887 字节（1.0.5）），以及配套数据文件。
* 已装 Atmosphère 的 Switch，以及 sphaira（或任何能为 NRO 安装转发器的启动器）。

仓库里没有任何游戏内容：没有 APK、没有数据、没有贴图。APK 与数据请自备。

## 构建

需要 devkitPro（devkitA64 与 devkitARM）以及 MSYS2。

```sh
./tools/setup_deps.sh     # 拉取并构建 libnx32 + Mesa 32 位（只跑一次）
./build.sh                # 32 位游戏程序（build/mc2bp_nx.nsp）
./launcher/build.sh       # 64 位启动器 NRO（launcher/mc2bp_nx.nro）
./package.sh              # 两者，并在 dist/ 生成发布压缩包
./tools/run_tests.sh      # 主机侧测试
```

`build.sh` 结尾会跑移植层自己的产物检查（`tools/check_nso.py`、`tools/check_npdm.py`），
所以 NSO 或 NPDM 有问题会在构建时失败，而不是等到主机上。

## 按键

本移植运行的版本（1.0.5）没有键盘概念：它的动作是画在屏幕上的 HUD 控件，引擎完全忽略
key-down。所以每个按键发两次——一次 Android 键码（1.0.0 能识别），一次对应屏幕控件的
触摸（1.0.5 需要）。触摸坐标来自 HUD 数据（`menus/HUDs/HUD1.array`）的 1024×600 设计空间。

| Switch | 动作 | 键码 | 屏幕控件 |
|---|---|---|---|
| **ZR** | 开火 | `BUTTON_R1` (103) | `Fire` (944, 480) |
| **ZL** | 瞄准 / 机械瞄具 | `BUTTON_L1` (102) | `iron_sight` (990, 566) |
| **A** | 下蹲 | `DPAD_CENTER` (23) | `crouch` (33, 572) |
| **Y** | 换弹 | `BUTTON_X` (99)——即 PS Vita 版的方块键 | — |
| **X** | — | `BUTTON_Y` (100) | — |
| **L** | 换枪 | — | `Weapon0` (762, 489) |
| **R** | 手雷 | — | 手雷按钮 (972, 342) |
| **B** | — | — | `Weapon1` (762, 489) |
| **+** | 暂停 | `BACK` (4) | — |
| **−** | 选择 | `BUTTON_SELECT` (109) | — |
| **十字键** | 方向 | `DPAD_*` (19–22) | — |
| **左摇杆** | 移动 | `DPAD_*`（1.0.0）| 在摇杆上合成拖动，中心 (128, 475)，半径 88 |
| **右摇杆** | 视角 | — | 在视角区域合成拖动 |
| **触摸屏** | 菜单、屏幕按钮 | — | 直接透传 |
| **R + L + −** | 把当前帧存为 `capture-NNN.bmp` | — | — |

两个靠实测而非猜测得来的细节：

* 左摇杆的合成触摸从摇杆控件框的**中心**（设计坐标 128, 475）开始。最初从框的上边缘
  开始——往上推就出框了，引擎把拖动读成了转视角。
* 摇杆回中之后，抬起会延迟几帧。引擎会忽略"同一个触摸点立刻重新按下"，没有这个迟滞，
  摇杆就只生效一瞬间然后停住。

两个摇杆都从所有 npad 槽位加上掌机槽读取：手柄落在哪个槽位是 hid 的事，而这是单人游戏，
所以底座上的 Pro 手柄和掌机的 Joy-Con 用同样的方式读取。

## 目录

| 路径 | |
|---|---|
| `source/` | 移植层：启动序列、JNI 应答、GL、音频、输入、配置 |
| `launcher/` | 安装并启动 32 位程序的 64 位 NRO |
| `runtime/` | 本移植所基于的 android32/dcr32 运行时（内嵌）|
| `tools/` | 构建、打包、校验与资源准备脚本 |
| `docs/` | 设计笔记、移植记录、构建说明 |

## 开场动画

引擎没有视频解码器：Android 上开场由平台的 `MediaPlayer` 播放，PS Vita 移植版用的是
`sceAvPlayer`。本移植自带一个小播放器（`source/mc2_intro.c`），读取简单的 MJPEG 容器，
所以 Logo 和开场动画依然能播：

```sh
python3 tools/make_intro.py Intro.mp4 logo.mjpeg      # 需要 ffmpeg
# 把 logo.mjpeg 拷到 sdmc:/switch/mc2bp_nx/
```

## 致谢

* [android32 / dcr32](https://github.com/aks796/android32) —— 本移植所基于的 32 位运行时。
* [MC2BPegasus-Vita](https://github.com/WolffsRoom/MC2BPegasus-Vita) —— PS Vita 移植版；
  它的启动序列、JNI 应答与输入模型是主要参考。
* [mc3_nx](https://github.com/Kaays/mc3_nx)、[mc4_nx](https://github.com/Kaays/mc4_nx)、
  [nova3-nx](https://github.com/markaurel13/nova3-nx) —— 目录结构、配置与启动器约定。
* Mesa（nouveau）、libnx、devkitPro。
* `stb_vorbis` 与 `stb_image`（公有领域）。

《现代战争 2：黑色飞马》及其全部素材版权归 Gameloft 所有。本仓库不包含其中任何部分；
移植层自身代码为 MIT —— 见 [LICENSE](LICENSE)。
