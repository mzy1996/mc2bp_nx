# 本机构建步骤（Windows + MSYS2 + devkitPro，不用 Docker）

上游 mc3_nx 的构建全在容器里跑（`ghcr.io/vita2hos/devcontainer/vita2hos`）。
本机没有 Docker，但 devkitPro 自带的 MSYS2 里有同等的工具链，下面是等价路径，
已实测通过（2026-11-27）。

## 0. 目录

```
MC2BP_NX/
├── deps/                 依赖源码（libnx32、mesa32、miniz、libdrm_nouveau）
├── runtime/              android32/dcr32 运行时（取自 mc3_nx，未改）
├── source/               MC2BP 移植层
├── launcher/             64 位 NRO（把 .nsp 装成 ExeFS override）
├── portlibs32/           mesa32 的 lib/ + include/
├── tools/                imports.cfg / imports_needed.txt / elf2nso32.py
├── build/                构建脚本与日志
├── build.sh              32 位程序（make 包装）
└── launcher/build.sh     64 位 launcher
```

## 1. libnx32 + miniz

```bash
# 在 MSYS2 里：deps/libnx32 是 aks796/libnx32 @35c0b5a 的源码
cd deps/libnx32 && ./build_libnx32.sh          # → deps/libnx32/prefix
# 安装到 runtime.mk 期望的位置，并补上 miniz
cp -R deps/libnx32/prefix/* /opt/devkitpro/libnx32/
bash build/build_miniz_and_drm.sh              # miniz → libnx32/lib, libdrm_nouveau → mesa32/
```

`build/build_miniz_and_drm.sh` 用 devkitARM 编译 miniz 3.0.2（需要一个
`miniz_export.h`，仓库里没有，脚本已生成）并装成
`/opt/devkitpro/libnx32/lib/libminiz.a` + `include/miniz/`。

## 2. Mesa（gl_mesa 渲染器）

```bash
bash build/build_mesa_msys.sh setup   # meson 配置
bash build/build_mesa_msys.sh build   # 764 个目标，约 6 分钟（16 线程）
cd deps/mesa32 && /usr/bin/ninja -C build/mesa install
cp -R deps/mesa32/prefix/lib deps/mesa32/prefix/include portlibs32/
```

这里踩了三个坑，改动都在 `deps/mesa32/build_mesa32.sh` 与 `build/pybin/python3`：

| 问题 | 现象 | 处理 |
|---|---|---|
| MSYS2 的 `/usr/bin/python3` 加载不了 `pyexpat` | Mesa 的 registry 生成器 `ImportError: No such process` | `build/pybin/python3` 垫片指向 mingw64 的 Python 3.14（有 mako、expat 正常），放在 PATH 最前 |
| Mesa 20.1 用 `distutils.version` | Python 3.12 已移除 distutils | `meson.build` 换成元组比较 |
| devkitARM 的 `int32_t` 是 `long` | C 里 `-Werror=incompatible-pointer-types`，C++ 里直接报错 | 给 Mesa 加 `-Wno-error=…`、`-fpermissive`，并 `-D__INT32_TYPE__=int -D__UINT32_TYPE__="unsigned int"` |

## 3. 32 位程序

```bash
python3 tools/needed_from_so.py build/apk     # 生成 tools/imports_needed.txt
python3 runtime/tools/gen_imports.py          # 生成 source/imports.c
./build.sh                                    # → mc2bp_nx.nsp
```

`devkitPro 的 elf2nso 只接受 AArch64`，所以 `Makefile` 覆盖了 `.nso` 规则，
用 `tools/elf2nso32.py`（Python，自己写的 ELF32→NSO，三段 LZ4 全字面量块）。

## 4. launcher

```bash
./launcher/build.sh                           # → launcher/mc2bp_nx.nro
```

## 5. 安装

见 `dist/README.txt`。
