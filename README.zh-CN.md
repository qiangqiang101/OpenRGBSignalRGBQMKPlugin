# OpenRGB SignalRGB QMK 插件

[English](README.md) | 简体中文

这是一个 OpenRGB 插件，用于识别刷了 **SignalRGB QMK 固件**的键盘，并把它们作为可逐键控制的普通设备添加到 OpenRGB 中。

OpenRGB 内置的 QMK 支持无法驱动这类键盘：它使用的是 QMK-OpenRGB 和 Keychron 协议，而 SignalRGB 固件只认 SignalRGB 自己的 raw HID 指令。本插件实现的就是这套协议。

需要支持**插件 API 5** 的 OpenRGB（OpenRGB 1.0 或更新版本）。

## 功能

- 识别所有在 QMK raw HID 接口（usage page `0xFF60`，usage `0x61`）上响应 SignalRGB 协议的键盘，无需维护按型号的 VID/PID 列表。
- 从固件读取 LED 数量，即使没有布局文件也能控制每一颗 LED。
- 两种模式：
  - **Direct**：由 OpenRGB 推送颜色。
  - **Firmware Effect**：键盘恢复为固件中保存的 QMK 灯效。
- 可直接导入 **SignalRGB 官方 QMK 插件脚本**（`.js`）中的按键布局，也支持简单的 JSON 布局文件。
- 键盘拔出再插入后自动重连。
- 关闭 OpenRGB 时恢复固件灯效。

## 安装

从 Release 页面（或某次工作流运行的 Artifacts）下载与你系统对应的文件：

| 系统 | 文件 |
|---|---|
| Windows 64 位 | `...-Windows-x64.zip` |
| Windows 32 位 | `...-Windows-x86.zip` |
| Debian 12 Bookworm / 13 Trixie（以及 Ubuntu、Mint 等） | `...-Debian-<bookworm\|trixie>-<amd64\|arm64\|i386\|armhf>.deb` |
| Fedora 44 | `...-Fedora-44-x86_64.rpm` |
| Flatpak 版 OpenRGB（Flathub） | `...-Flatpak-<x86_64\|aarch64>.flatpak` |
| 其他 Linux（amd64） | `...-Linux-amd64.tar.gz` |
| macOS | `...-MacOS-<Intel\|AppleSilicon>.zip` |

**Windows / macOS / Linux 压缩包：**把 `AnOpenRGBSignalRGBQMKPlugin.dll` / `.dylib` / `.so` 复制到 OpenRGB 的插件文件夹，然后重启 OpenRGB：

- Windows：`%APPDATA%\OpenRGB\plugins`
- Linux 和 macOS：`~/.config/OpenRGB/plugins`

文件名以 `An` 开头，是为了让 OpenRGB 先于 Effects 和 Visual Map 插件加载它，这样这两个插件才能看到键盘。

**.deb / .rpm：**用包管理器安装（`sudo apt install ./文件.deb`、`sudo dnf install ./文件.rpm`）。插件会被安装到 OpenRGB 的系统插件目录 `/usr/lib/openrgb/plugins`。请选择与你的 Debian 版本对应的 .deb。Ubuntu 24.04 和 Linux Mint 22 可以使用 Bookworm 包；Trixie 包需要 Qt 6.8 或更新版本。

**Flatpak：**`flatpak install --user ./OpenRGB-SRGB-QMK-Plugin-API5-Flatpak-x86_64.flatpak`。它会作为 Flathub 版 OpenRGB 的扩展 `org.openrgb.OpenRGB.Plugin.SignalRGBQMK` 安装。

插件页面位于 **Settings → SignalRGB QMK**。所有版本都针对插件 API 5（OpenRGB 1.0 及更新版本）。Windows 版与官方 OpenRGB 一样，使用 MSVC 2022 + Qt 6.8.3 编译。

## 布局

固件只会告诉插件有多少颗 LED，但不会说明每颗 LED 对应哪个按键。没有布局时，键盘会显示为一条 `LED 0 … LED n` 灯带，灯效依然可用。

布局文件存放在布局文件夹中：

- Windows：`%APPDATA%\OpenRGB\plugins\settings\SignalRGBQMK\layouts`
- Linux 和 macOS：`~/.config/OpenRGB/plugins/settings/SignalRGBQMK/layouts`

插件页面有 **Open Layouts Folder** 按钮。添加文件后，点击 **Rescan Keyboards**。

### 自动下载

如果布局文件夹里没有某个键盘的布局，插件会按 VID/PID 在 [SRGBmods/qmk-plugins](https://github.com/SRGBmods/qmk-plugins) 中查找对应脚本，转换后以 `<脚本名>.json` 保存到布局文件夹。之后都会使用这个 JSON 文件；如果删除了它，下次检测时会重新下载。

第一次查找需要读取仓库里的所有脚本来获取它们的 VID/PID（约 10 秒）。结果缓存在布局文件夹旁边的 `repo_index.json` 中，之后只会下载有改动的脚本。如果仓库里没有某个键盘的脚本，在 OpenRGB 重启之前插件不会再为它查找。把 `download_missing_layouts` 设为 `false` 可关闭自动下载。

Windows 使用 WinHTTP。Linux、macOS 和 Flatpak 使用系统自带的 libcurl；找不到 libcurl 时改用 `curl` 命令。

### 方式一：使用 SignalRGB 为你的键盘提供的插件

如果想自己提供脚本（例如修改过的版本），把 `.js` 文件放进布局文件夹即可。若存在同名的 `.json` 文件，则忽略 `.js` 文件。插件会读取脚本中的名称、VID/PID 以及 `vKeys` / `vKeyNames` / `vKeyPositions` 数组，但不会执行脚本。

有些脚本包含多个变体，例如 `vKeysProAnsi` 和 `vKeysProIso`。插件会选择能容纳固件所报告 LED 数量的最大变体。如果选错了，请参阅[手动选择布局](#手动选择布局)。

少数插件用子设备（sub-device）而不是 `vKeys` 数组来描述 LED（例如 KBDCraft Adam），这类脚本无法导入，请改写成 JSON 布局。

### 方式二：JSON 布局

```json
{
    "name": "My Keyboard",
    "vendor": "Me",
    "vid": "0x320F",
    "pid": "0x5044",
    "unique_id": [0, 0, 5],
    "keys": [
        { "led": 0, "name": "Esc", "x": 0, "y": 0 },
        { "led": 6, "name": "F1",  "x": 1, "y": 0 }
    ]
}
```

- `led` 是固件中的 LED 序号（即 QMK 中的 RGB Matrix 序号）。
- `x` / `y` 是网格坐标，用于生成 OpenRGB 的矩阵视图。
- `pid` 可以是一个列表。
- `unique_id` 可选，用于区分共用同一 VID/PID 的变体（例如 ANSI 与 ISO）。插件页面会显示每个键盘的 id。
- 一个文件可以包含一组布局，参见 [layouts/example-layout.json](layouts/example-layout.json)。

布局中没有提到的 LED 仍然可以控制，它们位于 **Other LEDs** 区域。

### 手动选择布局

布局 id 的格式是 `<不含扩展名的文件名>/<变体>`，例如 `GMMK_Pro_QMK_Keyboard/ProIso`。要强制使用某个布局，请在 OpenRGB 关闭时把以下内容加入 OpenRGB 的设置文件 `OpenRGB.json`：

```json
"SignalRGBQMKPlugin": {
    "layout_overrides": {
        "320F:5044": "GMMK_Pro_QMK_Keyboard/ProIso"
    },
    "restore_firmware_effect_on_exit": true,
    "skip_devices_handled_by_openrgb": true,
    "stream_without_replies": true,
    "download_missing_layouts": true
}
```

## 从不回复的固件

有些 SignalRGB 固件从不回应查询，但仍然接受颜色数据。例如 raw HID 端点为 64 字节的固件（`RAW_EPSIZE 64`，在 OpenRGB/SignalRGB 二合一固件中很常见）仍然发送 32 字节的回复，而 QMK 的 `raw_hid_send` 会静默丢弃长度不等于 `RAW_EPSIZE` 的数据包。SignalRGB 自己的插件从不需要回复，所以这些键盘在 SignalRGB 里能正常工作。

如果键盘完全不回复，*并且*有布局文件与它的 VID/PID 匹配，插件就会在不等待回复的情况下推送颜色，LED 数量取自布局。插件页面会注明这种情况。运行 VIA 但没有 SignalRGB 模块的键盘会回复 `0xFF`，仍会被跳过。把 `stream_without_replies` 设为 `false` 可关闭此功能。

根本的修复方法在固件中：使用 `RAW_EPSIZE` 大小的缓冲区，并通过 `raw_hid_send(packet, RAW_EPSIZE)` 发送回复。

## OpenRGB + SignalRGB 二合一固件

有些固件同时支持 OpenRGB QMK 协议和 SignalRGB 协议。如果 OpenRGB 内置的 QMK 支持已经在驱动某个键盘（你在 OpenRGB 的 **Settings → QMK** 中添加了它的 VID/PID），本插件会跳过它：两个控制器同时控制一个键盘会争抢颜色，而且内置控制器能直接从固件获取按键布局。把 `skip_devices_handled_by_openrgb` 设为 `false` 可让本插件仍然接管它。

## 编译

需要 CMake、Qt（与你的 OpenRGB 版本一致），Linux 上还需要 `libhidapi-dev`。

```sh
git clone --recursive <本仓库>
cmake -S . -B build -DCMAKE_PREFIX_PATH=<Qt 目录>          # 例如 D:/Qt/6.8.3/msvc2022_64
cmake --build build --config Release
```

在 Windows 上，加上 `-G "Visual Studio 17 2022" -A x64`。插件使用 OpenRGB 自带的 `hidapi-hotplug.dll`。

打包：执行 `cmake -DCMAKE_INSTALL_PREFIX=/usr ...` 并编译，然后在编译目录中运行 `cpack -G DEB` 或 `cpack -G RPM`。Flatpak 扩展由 [flatpak/org.openrgb.OpenRGB.Plugin.SignalRGBQMK.yml](flatpak/org.openrgb.OpenRGB.Plugin.SignalRGBQMK.yml) 构建。

[scripts/](scripts/) 中每种安装包都有一个构建脚本（`build-windows.ps1`、`build-deb.sh`、`build-rpm.sh`、`build-flatpak.sh`、`build-macos.sh`）。两套 CI 都调用这些脚本，你也可以自己运行；每个脚本开头都写明了应在什么环境下运行。

加上 `-DSIGNALRGB_QMK_BUILD_TESTS=ON` 还会编译：

- `SignalRGBQMKLayoutTests`：布局解析器测试。传入一个文件夹可检查你自己的布局文件：`SignalRGBQMKLayoutTests path/to/layouts`。
- `SignalRGBQMKProbe`：列出已连接的 QMK 键盘，以及它们是否运行 SignalRGB 固件。它只发送只读查询。

## 持续集成

| | GitHub Actions（[plugin-builds.yml](.github/workflows/plugin-builds.yml)） | GitLab CI（[.gitlab-ci.yml](.gitlab-ci.yml)） |
|---|---|---|
| 发布 | 发布 Release 时编译全部版本，并把文件附加到该 Release | 推送标签（tag）时编译全部版本，把文件上传到软件包仓库（Package Registry）并创建 Release |
| Pull / Merge Request | 编译全部版本 | 编译全部版本 |
| 手动 | **Actions → Run workflow** | **Build → Pipelines → Run pipeline** |

GitLab 的 macOS 运行器需要 Premium 或 Ultimate 订阅，因此除非 CI/CD 变量 `MACOS_RUNNERS` 为 `true`，那里的 macOS 任务需要手动启动。GitLab 上两个 macOS 包都在 Apple Silicon 上编译，其中 Intel 版为交叉编译，不运行测试。在 GitLab 上请通过推送标签来发布（不要在网页上手动创建 Release，否则会与流水线创建的 Release 冲突）。没有运行的 macOS 任务不会向 Release 添加文件。

## 故障排查

- **检测不到键盘**：运行 `SignalRGBQMKProbe`。如果显示 "not SignalRGB firmware"，说明键盘运行的是原厂或 VIA 固件，没有 SignalRGB 模块。请从 [SRGBmods/QMK-Binaries](https://github.com/SRGBmods/QMK-Binaries) 刷入 SignalRGB 版固件。
- **Linux 上什么都检测不到**：你的用户需要有访问键盘 `hidraw` 设备的权限（udev 规则）。
- **先关闭 SignalRGB**：同一时间只应有一个程序向键盘推送颜色。
- 检测的详细信息会写入 OpenRGB 日志，前缀为 `[SignalRGB QMK]`。

## 协议

本插件遵循 [SRGBmods/QMK_Community_Module](https://github.com/SRGBmods/QMK_Community_Module) 中的 SignalRGB 协议，使用 32 字节的 raw HID 数据包和以下指令：

| 指令 | ID |
|---|---|
| QMK 版本 | `0x21` |
| 协议版本 | `0x22` |
| 唯一 id | `0x23` |
| 推送颜色（每包最多 9 颗 LED） | `0x24` |
| 启用 SignalRGB 模式 | `0x25` |
| 禁用 SignalRGB 模式 | `0x26` |
| LED 数量 | `0x27` |
| 固件类型 | `0x28` |

## 许可证

GPL-2.0-or-later，与 OpenRGB 相同。
