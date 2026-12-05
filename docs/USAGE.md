# 部署与联机指南

[返回项目首页](../README.md) · [构建与测试](../BUILDING.md) · [项目结构](ARCHITECTURE.md)

## 选择运行方式

| 使用场景 | 入口 | 是否另开服务端 |
| --- | --- | --- |
| 本地游戏 / 图形选择 | `PatrixLauncher.exe` | 由选择的模式决定，无需手动预先启动 |
| 创建局域网房主 | `PatrixLauncher.exe --lan-host 31415` | 启动器管理服务端，不要重复启动同端口实例 |
| 加入已有房主 | `PatrixLauncher.exe --lan-join IPv4:端口` | 连接房主已启动的服务端 |
| 独立运行 LAN 服务端 | `PatrixLanServer.exe --port 31415` | 服务端单独运行；玩家仍通过启动器加入 |

下面的命令以 PowerShell 为例。客户端路径和 `192.168.1.10` 均为示例，请替换为实际值。

## 客户端版本

当前适配针对中国大陆服 v1.8「女神之怒」的原版 08061301 文件。关键模块由启动器进行 SHA-256 校验：

| 文件 | 源码要求的 SHA-256 |
| --- | --- |
| `Game.exe` | `816d3213dd374c0763e169616977091f9a36da5780a54e10bdcfa620a4d1d855` |
| `patrix_md.dll` | `a34aab2445cf2be4db0368f377f2a6fb3b8d484578bb65691114d021bc55c05d` |

可在客户端目录使用 `Get-FileHash .\Game.exe, .\patrix_md.dll -Algorithm SHA256` 核对。哈希相符只确认这两个文件的身份，不代表其他资源一定齐全。原版依赖 DLL、数据包、地图与素材也必须完整保留。

## 客户端部署

先按 [BUILDING.md](../BUILDING.md) 编译，再从仓库根目录执行：

```powershell
# 示例：已准备好的匹配客户端副本
$client = 'D:\Games\Patrix'
if (-not (Test-Path (Join-Path $client 'Game.exe'))) {
    throw '请先将 $client 改为实际客户端根目录。'
}

$programs = @(
    '.\build\bin\PatrixLanServer.exe'
    '.\build\bin\RebornNative.dll'
    '.\build\bin\PatrixReborn.exe'
    '.\build\bin\PatrixLauncher.exe'
)
Copy-Item -LiteralPath $programs -Destination $client

$web = Join-Path $client 'offline_dev\resources\web'
New-Item -ItemType Directory -Force -Path $web | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $client 'offline_dev\analysis') | Out-Null
Copy-Item -Path '.\offline_dev\resources\web\*.html' -Destination $web

Set-Location $client
.\PatrixLauncher.exe
```

若客户端已有同名适配程序，请先在其他目录备份后再更新；不要删除或覆盖原版 `Game.exe`、`patrix_md.dll` 及其资源。四个本项目程序应来自同一版本。

部署后的关键目录如下，原版其他文件不应删减：

```text
Patrix/
├─ Game.exe                     # 原版客户端
├─ patrix_md.dll                # 原版游戏核心
├─ …                            # 原版依赖与游戏资源
├─ PatrixLauncher.exe           # 本项目启动器
├─ PatrixReborn.exe             # 同一构建的启动 / 对局入口
├─ RebornNative.dll             # 本项目适配层
├─ PatrixLanServer.exe          # 本项目 LAN 服务端
└─ offline_dev/
   ├─ resources/web/
   │  ├─ welcome.html
   │  └─ news.html
   └─ analysis/                 # 运行诊断输出目录
```

不需要把整个源码目录和测试产物复制进客户端。启动器可执行文件所在目录就是运行根目录；从其他工作目录调用不会改变这一点。

## 图形入口

无参数运行 `PatrixLauncher.exe` 或 `PatrixReborn.exe` 会打开当前构建的图形选择入口。也可显式指定：

```powershell
.\PatrixLauncher.exe --lan-menu
```

选择本地游戏即可进入本地流程；创建或加入局域网时按界面填写端口或房主地址，再进入原生大厅操作。不要手动调用内部对局参数替代正常开局流程。

## 创建房主与加入

### 房主

```powershell
.\PatrixLauncher.exe --lan-host 31415
```

未填写端口时默认 `31415`。房主模式会启动并管理本机 `PatrixLanServer.exe`。

### 加入者

```powershell
.\PatrixLauncher.exe --lan-join 192.168.1.10:31415
```

地址格式必须是 `IPv4:端口`。其他电脑使用房主的局域网 IPv4，而不是 `127.0.0.1`；只有同机测试或加入本机独立服务端时才使用回环地址。

客户端、适配程序和服务端需保持版本一致。在原生大厅中创建或加入房间、选择模式/地图、调整席位并准备后开始。PVE 的 AI 队友数由开放席位、真人占用和自动补 AI 设置决定；例如一名真人开放四席时，在启用自动补位的情况下应补三名 AI。

### 网络与端口

- TCP 使用所选端口，负责会话与数据通信；同端口 UDP 用于局域网发现。
- 默认端口为 `31415`，修改时房主、加入参数及防火墙规则应保持一致。
- 确认 Windows 防火墙允许相应程序在正在使用的网络配置下通信。
- VPN、虚拟网卡、访客 Wi-Fi 或无线 AP 隔离可能影响发现；发现失败时先尝试直接填写 IPv4。

## 独立服务端

在构建目录或单独准备的服务端目录执行：

```powershell
.\PatrixLanServer.exe --port 31415
```

从仓库根目录测试则使用 `.\build\bin\PatrixLanServer.exe --port 31415`。客户端用 `--lan-join` 连接该服务端；不要再用 `--lan-host` 启动相同端口。

成功启动后，标准输出包含下列格式，`N` 是编译时协议版本号：

```text
PATRIX LAN READY port=31415 version=N
```

服务端监听 IPv4 TCP 地址 `0.0.0.0`，并尝试绑定同端口 UDP 发现套接字。独立运行时可在控制台按 `Ctrl+C` 请求退出。

### 数据位置

服务端默认将邮件、战队与恢复数据写入其可执行文件旁的 `RebornData/LanMail/`。无需手工执行数据库迁移；初始化由程序完成。指定其他目录时建议使用绝对路径：

```powershell
.\PatrixLanServer.exe --port 31415 --mail-store 'D:\PatrixData\LanMail'
```

也可使用环境变量 `REBORN_LAN_MAIL_STORE`。优先级为命令行 `--mail-store`、环境变量、默认位置。更换程序或迁移机器前先正常停止服务端，再备份需要保留的运行数据。

### 参数参考

| 程序 | 参数 | 作用 |
| --- | --- | --- |
| 启动器 | 无参数 / `--lan-menu` | 打开图形选择入口 |
| 启动器 | `--lan-host [端口]` | 创建房主；端口默认 31415 |
| 启动器 | `--lan-join IPv4:端口` | 连接已有房主或独立服务端 |
| 服务端 | `--port 端口` | 指定 1–65535 范围内的监听端口 |
| 服务端 | `--mail-store 目录` | 指定邮件、战队和恢复数据目录 |
| 服务端 | `--parent PID` | 关联父进程生命周期，通常由集成入口管理 |

当前服务端没有 `--help` 入口；参数以本表及 `lan/server.cpp::wmain` 为准。`--managed-worker`、`--supervise`、`--guard` 及启动器 `--match` 属于内部流程，不作为手工启动方式。

## 常见问题

| 现象 | 处理方法 |
| --- | --- |
| Game.exe / patrix_md.dll 缺失或版本不匹配 | 检查部署目录及上述模块哈希，使用完整的匹配客户端 |
| 原生客户端启动失败 | 确认四个本项目程序同版且同目录；检查适配 DLL、原版依赖与文本页面路径 |
| 双击后只有选择窗口，没有直接进入大厅 | 当前构建默认先显示图形入口，选择运行方式后继续 |
| 无法连接房主或版本不兼容 | 核对房主进程、IPv4、端口、防火墙及双方构建版本 |
| 端口绑定失败 / 服务端退出码 4 | 查看是否已有同端口进程，避免同时使用房主模式与独立服务端 |
| 其他电脑使用 127.0.0.1 连接失败 | 将地址改成房主实际局域网 IPv4 |
| MAIL STORE / TEAM STORE FAILED 或退出码 6 | 检查目标存储目录及父目录是否存在、可写，必要时指定 `--mail-store` |
| RECOVERY STORE INVALID 或退出码 7 | 停止服务端并备份现有数据，检查恢复存储及版本，不要在运行中删改文件 |
| PVE 队友少于预期 | 检查开放席位、真人占用、自动补 AI 设置，并确认双方采用同一构建 |
| 地图或模式与选择不一致 | 更新全部四个程序，并附上模式、地图、难度、是否同房再次开始等复现信息 |
| 大厅窗口化、只有对局全屏 | 属于当前设计；显示设置的全屏选项作用于实际对局 |

## 验证范围

构建和单元测试通过不等于完整游戏验收。已有功能验证包含同机 LAN、隔离原生观察与故障注入；物理前台、跨机器 LAN、多小时运行及自然 PVE 胜利仍未全部验收。模式行为与已知限制见[中文改动记录](../CHANGELOG.md)。
