# 首次实机测试排查流程

> 适用 v0.5.3+ · 日志默认显示在屏幕上（画到第一帧自动退场），同时也写进 `sdmc:/switch/mc2bp_nx/debug.log`

## 0. 上机前 30 秒检查

```powershell
# 数据完整性（约 2 秒）
python3 tools/check_data.py gameloft/games/GloftBPHP/data

# 产物结构（构建时已自动跑，这里可手动复核）
python3 tools/check_npdm.py mc2bp_nx.nsp 0x01000000000010D2
```

SD 卡上应该是：

```
switch/mc2bp_nx/mc2bp_nx.nro
switch/mc2bp_nx/<任意名>.apk
switch/mc2bp_nx/gameloft/games/GloftBPHP/data/{Constants.bin,2d.*,3d.*,...}
```

## 1. 成功时应该看到的日志顺序

launcher（64 位，普通文字控制台）先跑：

```
Game program build: 2026…
APK: <你的文件名>
  engine: libsandstorm2.so 7931887 bytes -- 1.0.5
game data: gameloft/games/GloftBPHP/data
Starting Modern Combat 2…
```

然后画面切到游戏程序（32 位），按顺序出现：

```
[mc2] running the engine's constructors
[mc2] constructors done
[mc2] globals: s_instance by name, isEnableTouch by name, initialized by name
[mc2] engine namespace Java_com_gameloft_android_GAND_GloftBPHP_ML_
[mc2] data: gameloft/games/GloftBPHP/data (1.0.x build)
[mc2] engine path: /sdcard/gameloft/games/GloftBPHP/
[mc2] rendering at 1280x720
[egl] config: RGBA8888 D24S8
[egl] vendor: nouveau
[egl] renderer: nouveau 之类（具体串由驱动决定）
[egl] version: OpenGL ES 2.0 Mesa 20.1.0-rc3
[mc2] nativeGetInfo done
[mc2] renderer nativeInit done (1280x720)
[mc2] media nativeInit done
[mc2] engine nativeInit done
[mc2] resumed, frame loop
[gl] glXXXOES -> core        （18 行，正常现象）
[mc2] frame 1: render … us
…
[mc2] N frames, 59.9 fps, engine ready      （每 10 秒一行心跳）
[mc2] the engine reports initialized at frame N
[audio] mixer started at 48000 Hz
```

**关键判据**：`[egl] renderer` 出现了具体字符串 + `[mc2] resumed` 之后还有 frame 行 = 至少跑起来了。

## 2. 决策树：停在哪 → 说明什么 → 下一步

| 最后看到的内容 | 含义 | 我需要你回传 | 可以自己先试的 |
|---|---|---|---|
| **连 launcher 文字都没有**（黑屏/回到 HOME） | 64 位 NRO 没起来，或不是从转发器图标启动 | 屏幕照片；`/atmosphere/crash_reports/` 最新一份 | 确认是点 HOME 图标（不是 hbmenu）；用 sphaira 重新装一次转发器 |
| `Start this from its own HOME-menu icon` | 从 hbmenu 启动了 | — | 按提示用 sphaira 做转发器，从 HOME 图标进 |
| `APK: MISSING` | 游戏目录里没有含 `lib/armeabi-v7a/libsandstorm2.so` 的 APK | `ls` 游戏目录的结果 | 换用完整 APK；或 `python3 tools/repack_apk.py <你的.so> "…v1.0.5.apk" mc2.apk` |
| `game data: MISSING` | 数据目录不对 | 你实际的目录树（`tree /f` 前 20 行） | 按 launcher 给出的提示摆放，注意层级要一模一样 |
| launcher 说 `Starting…` 之后**黑屏且无 `[mc2]` 行** | 32 位程序没起来（NPDM/override/32 位支持问题） | 屏幕照片 + crash 报告 | 确认 Atmosphère 版本；换 sd 卡根目录重试 |
| 停在 `[mc2] running the engine's constructors` | 引擎静态构造卡住/崩溃 | 这一行之后 20 行 | — |
| 停在 `[mc2] constructors done` 与 `engine namespace` 之间 | 符号解析/数据探测问题 | 完整 log | — |
| 停在 `[mc2] engine namespace` 后 | 数据目录选择或装载失败 | `[mc2] data:` 行 + `[io]` 行 | 跑 `check_data.py` 排除坏数据 |
| `[egl] no display / no config …` | Nouveau/EGL 没起来（最可能是固件兼容问题） | 这几行 + `[egl] extensions`（如果有） | — |
| `[egl] renderer` 为空或 `?` | 驱动起来了但查询不到信息 | 照片 | — |
| `[gl] glXXX is GLES 1 only … stubbed` | 引擎走了 GLES1 老设备路径（我们只有 ES2 上下文） | 出现的是哪几个函数名 | — |
| `[gl] glXXX is not in the GL backend: stubbed` | 引擎调了后端没有的 GL 入口（名字会打出来） | 那几行原文 | — |
| `[egl] probe … glClear 0x0` | GL 导入在加载时绑成了 NULL（严重） | 两行 probe 原样 | — |
| `[egl] probe before a context` 与 `probe:` 的指针不同 | Mesa 的返回依赖上下文（说明加载时绑的可能是占位实现） | 两行原样 | — |
| 到 `[mc2] resumed` 后黑屏但**有 frame 行** | 渲染了但画面不对（纹理/视口） | `R+L++` 截的 `capture-NNN.bmp` | 把 config.ini 的 resolution 改成 `720` 再试 |
| 心跳行 fps 很低（例如 3.0 fps）但一直在打 | 活着但很慢（着色器编译/资源加载/驱动慢） | 连续 3 行心跳 | 等；若持续 1 分钟仍如此，把 log 发我 |
| frame 行里第一个数字很大（例如 `render 3000000 us`） | 首帧极慢（着色器编译/资源加载），不一定是卡死 | 该行 + 之后 10 行 | 等 30 秒看是否继续 |
| 进游戏但**无声** | 音频路径 | `[audio]` 开头的全部行 | — |
| 玩一会儿崩 | 内存/资源 | crash 报告 + log 末尾 50 行 | — |

## 3. 回传什么（照这个来最省事）

1. **屏幕照片**：任何阶段都行，哪怕是黑屏——黑屏也能看出是"全黑"还是"有背光无画面"。
2. **`debug.log` 前 100 行**（如果跑到帧循环，再附最后 50 行）。
3. **崩溃的话**：`/atmosphere/crash_reports/` 里最新那份（文件名带时间戳）。
4. **一句话**：卡在第几秒、看到什么、声音有没有。

## 4. 日志里各前缀的含义

| 前缀 | 来自 | 含义 |
|---|---|---|
| `[boot]` | 运行时 | APK 查找、包名、标题检查 |
| `[mc2]` | 移植层 | 启动序列各阶段、帧耗时、引擎就绪 |
| `[egl]` | 移植层 | EGL/Nouveau 初始化与驱动字符串 |
| `[gl]` | 移植层 | GLES1 `*OES` 别名接上、截图请求 |
| `[audio]` | 移植层 | 解码、混音泵、欠载统计 |
| `[input]` | 移植层 | 手柄初始化 |
| `[io]` | 运行时 | 文件打开/失败（含 Android 路径映射结果） |
| `[jni]` | 运行时 | 未应答的 Java 调用（`unhandled`）与字段访问 |
| `[mmap]` / `[svc]` | 运行时 | 内存映射、服务初始化 |
