# 构建与测试指南

[返回项目首页](README.md) · [部署与联机](docs/USAGE.md) · [改动记录](CHANGELOG.md)

## 环境要求

| 项目 | 要求 |
| --- | --- |
| 操作系统 | Windows 10 / 11 |
| 编译工具 | Visual Studio 2022 或 Build Tools，安装“使用 C++ 的桌面开发”及 MSVC x86/x64 工具 |
| SDK | Windows 10 / 11 SDK，包含头文件、x86 库及资源编译器 `rc.exe` |
| 语言与平台 | C++17、x86、MSVC；64 位 Windows 上仍构建 x86 程序 |
| 版本管理 | Git |
| 运行时数据支持 | 服务端通过 Windows SQLite API 使用本地存储，不要求部署独立数据库服务 |

编译及九套独立单元测试不需要原版客户端、不依赖 Python。启动实际游戏才需要匹配的客户端程序及资源。

## 获取源码

```powershell
git clone https://github.com/TeDaShiZiTou/Patrix_CN0806_Server.git
Set-Location .\Patrix_CN0806_Server
```

下列命令均从仓库根目录执行。普通 PowerShell / CMD 中，`patrix_build_env.cmd` 会通过 Visual Studio Installer 的 `vswhere.exe` 查找工具链并加载 x86 环境；也可直接使用 **x86 Native Tools Command Prompt for VS 2022**。

如果当前已处于 x64 Developer Prompt，请重新打开 x86 环境。不要将输出平台改为 x64：原生适配层使用目标客户端的 x86 调用约定、地址和结构布局。

## 编译命令

### 仅服务端

```powershell
.\offline_dev\build_lan.cmd
if ($LASTEXITCODE -ne 0) { throw '服务端构建失败。' }
```

### 完整构建

```powershell
.\offline_dev\build.cmd
if ($LASTEXITCODE -ne 0) { throw '完整构建失败。' }
```

完整构建依次编译 LAN 服务端、资源定义、`RebornNative.dll` 和 `PatrixReborn.exe`，再将启动程序复制为兼容名称 `PatrixLauncher.exe`。两个启动文件来自同一次构建，并非两套独立实现。

## 构建产物

| 目录 / 文件 | 说明 |
| --- | --- |
| `build/bin/PatrixLanServer.exe` | 可独立启动的 LAN 服务端 |
| `build/bin/RebornNative.dll` | 原生大厅与客户端流程适配 DLL |
| `build/bin/PatrixReborn.exe` | 启动器及对局执行入口 |
| `build/bin/PatrixLauncher.exe` | 与上述入口相同内容的兼容名称 |
| `build/obj/` | 编译中间产物 |
| `build/tests/` | 单元测试可执行文件及中间产物 |

构建脚本只写入仓库内的 `build/`，不会自动覆盖其他目录的游戏。需要运行时，按[部署指南](docs/USAGE.md#客户端部署)复制到准备好的匹配客户端副本。

## 单元测试

```powershell
.\offline_dev\tools\test.cmd
if ($LASTEXITCODE -ne 0) { throw '单元测试失败。' }
```

脚本顺序运行九套测试，任一编译或执行失败即以非零状态退出：

| 测试标签 | 覆盖内容 |
| --- | --- |
| `bots` | PVP / PVE AI、出生与移动等规则 |
| `hud-melee` | HUD 布局与近战几何判定 |
| `cooperative` | 合作 PVE 规则与状态 |
| `bot-fire` | AI 开火、散布与相关战斗逻辑 |
| `spread` | 单机散布规则 |
| `dx9` | Direct3D 9 兼容层生命周期 |
| `frame-pacing` | 帧节奏与相关时序 |
| `startup-exit` | 启动、退出和资源管理边界 |
| `repair` | 修复检查集合，包括账号、社交、角色与对局等模块 |

全部成功时输出：

```text
All 9 C++ test suites passed.
```

`tests/fixtures/level-exp.ini` 是依据当前 C++ 等级阈值生成的测试向量，供 `achievement_expansion_checks.h` 使用；它不是原版资源，也不是独立的原版数值一致性证明。

## 持续集成

[Windows x86 工作流](.github/workflows/build.yml) 在 push、Pull Request 或手动触发时运行。环境为 `windows-2022`，加载 x86 MSVC，然后执行与本地相同的 `build.cmd` 和 `test.cmd`。

CI 验证编译与独立单元测试，不启动原版游戏，不代表实机对局、跨机器联机或长时运行验收。

## 常见构建问题

| 现象 | 检查方法 |
| --- | --- |
| 找不到 Visual C++ tools / `cl.exe` | 在 Visual Studio Installer 安装 C++ 桌面开发及 MSVC x86/x64；确认 `vswhere.exe` 存在 |
| 提示需要 x86 Developer Prompt | 退出 x64 工具环境，重新打开 x86 Native Tools 命令提示符 |
| 缺少 `Windows.h`、`rc.exe` 或 x86 系统库 | 安装完整 Windows SDK，并确认该 SDK 的 Include、Lib/x86 与 bin 工具可用 |
| 路径包含空格时命令失败 | 通过 `.\offline_dev\build.cmd` 调用，不手工拼接未加引号的编译命令 |
| 链接器无法写入 exe / DLL | 关闭正在使用该构建产物的测试程序或服务端后重试 |
| 编译成功但启动器报告客户端缺失 | 构建目录不是游戏客户端目录；按[部署指南](docs/USAGE.md)准备原版文件并部署产物 |

## 资源与版本

仓库中的 `reborn.rc` 保留文本对话框和版本资源，欢迎页为文本页面；不附带原版图标、宣传图、地图、贴图、音乐或游戏核心 DLL。项目首页 Banner 仅用于仓库展示，不是游戏运行资源。

当前适配面向原版 08061301 文件，启动器会校验关键模块。源码使用原生 RVA 与结构偏移，不应通过删除校验来强行兼容其他版本；客户端版本信息见[运行说明](docs/USAGE.md#客户端版本)。
