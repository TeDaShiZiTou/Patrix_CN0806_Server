![Patrix 纸客帝国](docs/assets/Patrix_Banner.png)

# Patrix CN0806 Server

**面向《纸客帝国》中国大陆服 v1.8「女神之怒」客户端的 Windows C++ 服务端与客户端适配项目。**

本地游戏 · 局域网大厅与房间 · PVP / PVE · AI 队友与对手 · 原生体验修复

[![构建与单元测试](https://github.com/TeDaShiZiTou/Patrix_CN0806_Server/actions/workflows/build.yml/badge.svg)](https://github.com/TeDaShiZiTou/Patrix_CN0806_Server/actions/workflows/build.yml)
![平台：Windows x86](https://img.shields.io/badge/Windows-x86-0078D4)
![语言：C++17](https://img.shields.io/badge/C%2B%2B-17-00599C)

[快速上手](#快速上手) · [构建指南](BUILDING.md) · [部署与联机](docs/USAGE.md) · [项目结构](docs/ARCHITECTURE.md) · [改动记录](CHANGELOG.md)

## 项目介绍

本项目由 **C++ LAN 服务端、原生客户端适配 DLL 与启动器** 组成：服务端负责大厅、房间和联机会话等共享状态；适配层连接匹配的原版客户端，处理本地功能、游戏流程和原生兼容修复。并不是把整个游戏重写成独立服务端，也不是 Python 服务端。

仓库提供源代码、编译脚本、测试和文档。运行游戏仍需自行准备合法取得、版本匹配的原版客户端；仅克隆仓库或启动服务端不会自动获得客户端及游戏资源。

## 功能概览

| 模块 | 当前实现 |
| --- | --- |
| 启动与本地功能 | 图形启动入口、本地角色与装备、原生大厅接入、进出对局生命周期管理 |
| 局域网大厅 | 房主创建、IPv4 加入、房间与席位、准备状态、聊天、重连与状态恢复 |
| 社交与持久化 | 好友、邮件、战队与恢复数据，按相应模块写入本地存储 |
| PVP | 激斗、团队激斗、道具战、金币战的已有适配与规则衔接 |
| PVE | 天空之城、黄金十二宫及难度选择；按开放席位补充 AI 队友 |
| AI | PVP / PVE 移动与战斗、视线与散布、传送点与跨落差导航、补给及原生道具使用 |
| 训练 | 原生四项训练课程的入口、配装、成绩与完成流程修复 |
| 显示与战斗修复 | 仅对局无边框全屏、高分辨率 HUD、近战判定、死亡动作衔接、复活位置及场景分区同步 |

这里列出的是代码覆盖范围，不代表全部地图、武器、流程和运行条件均已完成实机验收。详细变化见 [CHANGELOG.md](CHANGELOG.md)。

## 快速上手

### 1. 获取源码与准备环境

安装 **Git、Visual Studio 2022 / Build Tools 的“使用 C++ 的桌面开发”组件，以及 Windows SDK**。目标平台为 **x86**，即使系统是 64 位也不要改成 x64 构建。

在 PowerShell 中执行：

```powershell
git clone https://github.com/TeDaShiZiTou/Patrix_CN0806_Server.git
Set-Location .\Patrix_CN0806_Server
```

### 2. 编译

从仓库根目录执行。脚本可通过 `vswhere` 查找工具链，也可在 x86 Native Tools 命令提示符中运行：

```powershell
# 构建服务端、客户端适配 DLL 和两个启动入口
.\offline_dev\build.cmd
if ($LASTEXITCODE -ne 0) { throw '构建失败，请检查编译输出。' }

# 运行九套 C++ 单元测试
.\offline_dev\tools\test.cmd
if ($LASTEXITCODE -ne 0) { throw '单元测试失败。' }
```

只需要服务端时，可单独执行 `.\offline_dev\build_lan.cmd`。构建不需要 Python，也不需要先安装独立 MySQL 服务。

| 输出文件 | 用途 |
| --- | --- |
| `build/bin/PatrixLanServer.exe` | LAN 服务端 |
| `build/bin/RebornNative.dll` | 原生客户端适配层 |
| `build/bin/PatrixReborn.exe` | 游戏启动入口 |
| `build/bin/PatrixLauncher.exe` | 同一启动程序的兼容文件名 |

### 3. 部署到匹配客户端

将上述四个文件放入匹配客户端的根目录，与 `Game.exe`、`patrix_md.dll` 和原版资源同级，并复制仓库中的 `offline_dev/resources/web/` 文本页面。完整的 PowerShell 部署示例及目录布局见[部署与联机指南](docs/USAGE.md#客户端部署)。

从客户端目录启动：

```powershell
.\PatrixLauncher.exe
```

无参数启动会打开图形入口，可选择本地游戏、创建局域网房主或加入房主。首次使用建议先完成本地启动，再尝试联机。

### 4. 局域网联机

在房主电脑的客户端目录运行：

```powershell
.\PatrixLauncher.exe --lan-host 31415
```

在另一台电脑的客户端目录运行，下面的 IPv4 地址需替换为房主实际地址：

```powershell
.\PatrixLauncher.exe --lan-join 192.168.1.10:31415
```

房主模式会管理服务端进程，不必再手动启动同端口的服务端。双方应使用匹配的客户端及同一版本的本项目程序。默认使用 TCP `31415`；局域网发现使用同端口 UDP。独立服务端、端口设置与排障见[运行说明](docs/USAGE.md)。

## 项目结构

```text
Patrix_CN0806_Server/
├─ offline_dev/
│  ├─ lan/                 # LAN 服务端、协议、联机会话与存储
│  ├─ src/                 # 启动器、客户端适配、AI 与游戏流程修复
│  ├─ resources/           # 文本资源定义与启动页面
│  ├─ tools/               # 工具链发现脚本与 C++ 单元测试
│  ├─ build.cmd            # 完整构建
│  └─ build_lan.cmd        # 仅构建服务端
├─ tests/fixtures/         # 独立测试数据
├─ docs/                   # 部署、架构与文档图片
├─ .github/workflows/      # Windows x86 持续集成
├─ BUILDING.md             # 构建与测试指南
└─ CHANGELOG.md            # 中文改动记录
```

更详细的模块边界和源码入口见[项目结构与开发导航](docs/ARCHITECTURE.md)。

## 验证状态

- 已有发布提交的本地完整构建、九套 C++ 单测，以及 GitHub Actions 的 Windows x86 构建与单测通过；最新结果以页面顶部的构建状态为准。
- 原生功能的已有观察包含隔离 QA 构建和定向测试，不能替代全部正式客户端场景验收。
- 物理前台输入与全屏切换、跨机器 LAN、多小时稳定性、自然 PVE 通关等仍需进一步验证；不承诺 AI 能独立完成两张 PVE 地图。

## 文档与反馈

| 文档 | 内容 |
| --- | --- |
| [构建与测试](BUILDING.md) | 工具链、编译命令、产物、九套测试及构建排障 |
| [部署与联机](docs/USAGE.md) | 客户端目录、图形入口、房主/加入、独立服务端、参数与常见问题 |
| [项目结构](docs/ARCHITECTURE.md) | 服务端、适配层、AI 与关键源码位置 |
| [改动记录](CHANGELOG.md) | 按功能归类的中文改动与验证边界 |
| [权利说明](NOTICE.md) | 原版内容及既有代码的分发边界 |

反馈问题请使用 [Issues](https://github.com/TeDaShiZiTou/Patrix_CN0806_Server/issues)，说明客户端版本、使用的提交号、启动方式、模式与地图、复现步骤和实际现象。欢迎提供可复现的问题报告与 Pull Request。

## 权利说明

本项目不是官方服务。游戏名称、商标及第三方内容的权利归各自权利人所有；本仓库未另行附加 MIT / GPL 等许可证。使用及分发前请阅读 [NOTICE.md](NOTICE.md)。
