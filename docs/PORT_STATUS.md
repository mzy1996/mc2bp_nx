# Modern Combat 2: Black Pegasus — Switch 移植状态报告

> 版本 0.4.1 · 2026-11-27 · 对应产物 `dist/mc2bp_nx_sd_v0.4.1.zip`

## 一、一句话

游戏本体 `libsandstorm2.so`（ARMv7）以 **AArch32 原生**运行在大气层上，Java 层由 C 实现应答，
图形走 Mesa/Nouveau 的 GLES 2，音频走 stb_vorbis + audout。**构建可复现、产物结构已校验，
尚未在实机运行。**

## 二、交付物

| 文件 | 作用 |
|---|---|
| `launcher/mc2bp_nx.nro` | 64 位 NRO，内含 32 位程序；首次启动把它装成转发器的 ExeFS override |
| `mc2bp_nx.nsp` | 32 位程序（`main`=NSO + `main.npdm`，`is_64_bit:false`） |
| `dist/mc2bp_nx_sd_v0.4.1.zip` | 上面两者的 SD 卡打包 + 说明 |

## 三、代码结构

```
source/
  port_config.h    版本/包名/数据目录/APK 角色表（纯宏：汇编器也包含它）
  mc2_main.c       port_load（装库）+ port_run（启动序列、主循环、诊断）
  mc2_jni.c        90 条 Java 应答 + port_jni_invoke 钩子
  mc2_gl.c         EGL 上下文、glGetString 日志、截图
  mc2_gl_oes.c     18 个 GLES1 *OES 别名 → 核心函数（port_gl_wrap）
  mc2_audio.c      Ogg 解码 + 24 声部混音 + audout 泵（22 个钩子）
  mc2_input.c      按键表（引用计数）、径向死区、触摸、右摇杆合成触摸
  mc2_config.c     config.ini 选项表
  mc2_libc.c       bionic fpos_t 与 libgcc 缺失符号
  imports.c        由 gen_imports.py 生成（178 条导入）
  stb_vorbis.c     Ogg Vorbis 解码（public domain）
launcher/source/mc2_launcher.c   启动前预检：数据目录 + 引擎版本
tools/            imports 生成、ELF32→NSO、NSO 校验、APK 重打包
runtime/          android32/dcr32（上游，未改）
```

## 四、已验证项（附方法）

| 项 | 证据 |
|---|---|
| 11 个必需 JNI 入口齐全 | `readelf --dyn-syms` 逐个比对 v1.0.5 与 v1.0.0，全部 OK |
| JNI 参数个数/顺序正确 | 反汇编 `GameRenderer_nativeResize`（内部 `glViewport(0,0,w,h)`）、`GameRenderer_nativeInit`（r2/r3/[sp+32]/[sp+36]）、`Game_nativeGetInfo`（4 个 jstring 各 `GetStringUTFChars`+`strdup`） |
| 导入符号 178/178 有落点 | `gen_imports.py`：`0 MISSING` |
| GL 覆盖 152/152 | 134 个 Mesa 直接提供 + 18 个 OES 别名；确认 `so_resolve_symbol` 对 `gl*` 回退到 `dcr_gl_lookup`，其中调用 `port_gl_wrap` |
| NSO 格式正确 | `tools/check_nso.py`：LZ4 块解码长度、SHA-256、与 ELF `PT_LOAD` 的 offset/vaddr/size 全部一致 |
| NSP 结构正确 | PFS0 解析：`main`=NSO0、`main.npdm`=META |
| **launcher 能装上并重定向** | `tools/check_npdm.py` 复刻 `dcr_exefs.h` 的 `npdm_info`：META / ACI0@aci0 / ACID@acid+0x200 / `program_id` 匹配 / `is_64_bit=0` / ACID 范围可改写 |
| **引擎全局量按符号解析** | `Application::s_instance` / `isEnableTouch` / `initialized` 在两个已知版本中都是导出的 4 字节 OBJECT，`so_try_find_addr_rx` 按名取，取代 Vita 版的硬编码 .bss 偏移（修正：v1.0.5 上取不到 `Application*` 会导致触摸/视角全部失效） |
| **JNI 覆盖面（枚举法）** | 引擎把缓存的 jmethodID 存成 `_ZL…ID` 静态变量：21 个音频 + 19 个其它 = **40 个方法名，应答表 0 缺失** |
| **JNI 覆盖面（字符串法）** | 引擎中与 JNI 签名串相邻的 42 个方法名，**全部**命中应答表（0 缺失） |
| **两套数据布局的路径映射** | 对照 `dcr_path.c` 规则逐条验证：`/sdcard/gameloft/...` → `<root>/gameloft/...`（1.0.x）；`/storage/emulated/0/Android/data/<ANMP 包>/files/...` → `<root>/Android/...`（1.2.7，因包名不同不命中 external 规则而落到子目录规则）；1.2.7 的内部目录由 `port_path_fixup` 补映射到 `<root>/data/` |
| **JNI 参数类型安全** | `arg_i`/`arg_d`/`arg_s` 先按签名校验该位置的类型再读，参数顺序不同的构建不会把整数当指针解引用 |
| **ELF 装载前提** | 引擎内存跨度 5.5MB（1.0.5）/ 6.3MB（1.0.0）< 运行时预留 32MB；首段 `R E`、次段 `RW`；`.init_array` 340 项 |
| **重定位类型** | 只有 `RELATIVE`/`ABS32`/`JUMP_SLOT`/`GLOB_DAT` 四种，与 loader 实现完全一致；无 TLS/COPY/IFUNC |
| **符号版本与 SYMBOLIC** | 无 `.gnu.version*` 段、UND 符号不带版本后缀，名字匹配可用；`DT_SYMBOLIC` 无影响（导入表只含模块未定义的符号） |
| **运行时 dlopen** | 引擎 `dl*` 导入为 0，不会在运行时加载别的库 |
| **构建自检** | `build.sh` 每次构建后自动跑 `check_nso.py` + `check_npdm.py`，非 0 即失败 |
| 可复现构建 | 删除 build/、elf、nsp、nro、romfs 后 `./build.sh && ./launcher/build.sh` 一次通过 |
| 线程/mmap 等运行期依赖 | 12 个 `pthread_*` 均由运行时提供；`b_mmap` 支持文件映射（pread 到匿名内存） |
| 22 个音频钩子签名 | 声明与实现逐条比对一致 |
| 版本自适应 | v1.0.0 与 v1.0.5 的 Java 命名空间相同（`GAND_GloftBPHP_ML`），检测分支覆盖两者 |

## 五、未验证 / 风险（按可能性排序）

1. **Mesa/Nouveau 在 FW 23.0.1 上能否初始化** —— 运行时定位 "FW 21+"，23.0.1 更新，nv 服务若有变动会在此失败。
   证据：`[egl] vendor/renderer` 是否为空。
2. **JNI 应答是否覆盖引擎实际调用的全部方法** —— 表来自 Vita 版实测，理论上完整；缺口会以 `[jni] unhandled` 出现。
3. **引擎构造函数/主循环是否在我们缺失的某个环境假设上崩** —— 以 `[mc2] constructors done` 与首帧日志判断。
4. **ATC 纹理路径** —— 移植层不伪造 ATC 扩展，交给引擎自带解压；若贴图异常属此项。
5. **音频** —— 解码与混音均为新代码，未见 `[audio] mixer started` 或 `underruns` 增长即为异常。

## 六、首次实测步骤

1. SD 卡按 `dist/README.txt` 第二节布局放好（NRO、APK、`gameloft/games/GloftBPHP/data/`）。
2. sphaira → Homebrew → `mc2bp_nx` → Install Forwarder。
3. HOME 点图标。**这次启动日志会直接显示在屏幕上**（画到第一帧后自动退场）。

需要回传：

- 屏幕照片（任何阶段，哪怕是黑屏）
- `sdmc:/switch/mc2bp_nx/debug.log` 前 100 行
- 若崩溃：`sdmc:/atmosphere/crash_reports/` 最新一份
- 若能进游戏：`R+L++` 截的 `capture-NNN.bmp`

## 七、按日志定位的路线图

| 最后看到 | 说明 | 下一步 |
|---|---|---|
| 只有 launcher 控制台 | 32 位程序没起来 | 查 forwarder 安装、NPDM、Atmosphère 32 位支持 |
| `[mc2] engine namespace` 之后停 | 数据目录或装载问题 | 看 `[mc2] data:` 与 `[io]` |
| `constructors` 停 | 引擎静态构造卡住 | 反汇编定位，或跳过可疑构造 |
| `renderer nativeInit` 之前停 | EGL 没起来 | 看 `[egl]` 与 nouveau 相关日志 |
| `[mc2] resumed` 之后黑屏 | 渲染/纹理问题 | `capture-NNN.bmp` + `[gl]` |
| 进游戏但无声 | 音频 | `[audio]` 行与 `underruns` |

## 实机验证记录（2026-11-27，Atmosphère 1.12.1 / FW 23.0.1）

已经跑通并现场确认的部分：

| 项目 | 证据 |
|---|---|
| 32 位程序启动 | 系统加载 override 成功，`[mc2] engine build:` 一行可见 |
| 图形 | `nouveau / NV120 / OpenGL ES 3.2 Mesa 20.1.0-rc3`，1280x720 稳定 60.1 fps |
| 引擎初始化 | `nativeGetInfo / nativeInit / nativeResize / nativeResume` 全部返回并进入帧循环 |
| 音频 | `audout 48000 Hz 2ch`，主菜单音乐可听（`mus_SandStorm_MainTitle.ogg`，2445829 帧） |
| 触摸（面板） | 菜单可点选 |
| 虚拟摇杆 | 左摇杆合成触摸可正常行走 |
| 视角 | 右摇杆合成触摸可转视角 |

过程中修掉的、只有实机才能暴露的问题（按发现顺序）：

1. `PORT_APK_ROLES` 包名前缀写了 `com.gameloft.android.*`（含星号），而运行时不剥星号 → 32 位程序判定 "not the game"；launcher 因不解析 manifest 而放行，两者行为不一致。
2. 启动序列把假指针（`&dummy_game_object`）当 `jclass` 传给 11 个 native：引擎用它 `GetMethodID` 得到全 0，日志出现 11960 条 `call through a bad method ID`，音频与大部分 Java 交互失效。
3. `hidGetTouchScreenStates()` 返回的是**状态数量**而非 `Result`，用 `R_FAILED` 判断导致"有触摸时反而直接 return"。
4. 面板触摸的抬起事件发在 (0,0)，而引擎在 `type=3` 分支同样读取 x/y 调 `touchEnded` → 按钮永远点不中。
5. `rt_pad_slot(pad, 0)` 只读 player 1，掌机模式下手柄在 `HidNpadIdType_Handheld` 槽 → 所有按键读到 0。

## 版本差异（实测）

| | 1.0.0（6394280 B） | 1.0.5（7931887 B） |
|---|---|---|
| `appOnKeyDown` | 88 字节，完整实现 | 2 字节 `bx lr`，空函数 |
| `appOnKeyUp` | 88 字节 | 64 字节 |
| `appOnTouch` | 348 字节 | 196 字节 |
| 移动方式 | 物理方向键 | 屏幕虚拟摇杆（Thumbstick HUD 控件） |
| 中文 | 无 | 有 |

结论：**控制模型随版本不同，不能混用**。移植层同时发送键码与 HUD 触摸，各自取用。
数据也不能跨版本混用（`Constants.bin`/`2d.pak`/`3d.pak`/`texts.pak` 大小均不同）。