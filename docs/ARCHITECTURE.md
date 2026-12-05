# 项目结构与开发导航

[返回项目首页](../README.md) · [构建与测试](../BUILDING.md) · [部署与联机](USAGE.md)

## 运行组件

```text
启动器 PatrixLauncher.exe / PatrixReborn.exe
  ├─ 图形选择、本地启动、创建房主或加入房主
  ├─ 启动匹配的 Game.exe，并加载 RebornNative.dll
  └─ 根据大厅流程进入对局执行入口

RebornNative.dll / 对局入口
  ├─ 原生大厅与本地后端适配
  ├─ 角色、装备、模式与对局流程
  ├─ AI、显示、输入和战斗兼容修复
  └─ LAN 会话通信 ───────── PatrixLanServer.exe
                           ├─ 大厅、房间与会话
                           ├─ 聊天、邮件与战队
                           └─ 本地持久化及恢复
```

这是运行职责示意，不是逐函数调用图。服务端不是独立渲染或执行完整原版游戏的程序；原生客户端及匹配资源仍负责游戏表现和相应原生逻辑。

## 服务端与联机

| 位置 | 主要职责 |
| --- | --- |
| [lan/server.cpp](../offline_dev/lan/server.cpp) | `wmain` 启动参数、套接字、请求处理、大厅与生命周期 |
| [lan/wire.h](../offline_dev/lan/wire.h) | 消息头、操作码、协议约定、连接与地址解析 |
| [lan/launcher.h](../offline_dev/lan/launcher.h) | 启动器管理的服务端进程 |
| [lan/lobby_client.h](../offline_dev/lan/lobby_client.h) | 大厅连接与会话交互 |
| [lan/battle_client.h](../offline_dev/lan/battle_client.h) | 对局通信 |
| [lan/mail_store.h](../offline_dev/lan/mail_store.h)、[team_store.h](../offline_dev/lan/team_store.h)、[restart_store.h](../offline_dev/lan/restart_store.h) | 邮件、战队和恢复数据存储 |

## 客户端适配与游戏流程

| 位置 | 主要职责 |
| --- | --- |
| [src/offline_host.cpp](../offline_dev/src/offline_host.cpp) | `WinMain`、启动器参数、原生启动、对局入口及清理顺序 |
| [src/native_launcher.h](../offline_dev/src/native_launcher.h) | 启动原版客户端并加载适配层 |
| [src/native_backend.cpp](../offline_dev/src/native_backend.cpp) | 原生大厅、本地后端、模式 / 地图参数到对局的衔接 |
| [src/pvp_bots.h](../offline_dev/src/pvp_bots.h) | AI 控制、出生同步、移动、道具与战斗行为 |
| [src/native_death_fix.h](../offline_dev/src/native_death_fix.h) | PVP 原生死亡动作交接修复 |
| [src/hud_layout_fix.h](../offline_dev/src/hud_layout_fix.h)、[melee_hit_fix.h](../offline_dev/src/melee_hit_fix.h) | 高分辨率 HUD 与近战命中修复 |
| [src/dx9_compat.h](../offline_dev/src/dx9_compat.h) | Direct3D 9 兼容层 |

原生 RVA、数据偏移和调用约定依赖当前客户端版本。修改时应保留原生资源、时序和模式边界，避免把定向测试结果描述为全部游戏内容的兼容保证。

## 构建与测试入口

- [build_lan.cmd](../offline_dev/build_lan.cmd)：仅编译 LAN 服务端。
- [build.cmd](../offline_dev/build.cmd)：构建服务端、适配 DLL 及启动入口。
- [tools/patrix_build_env.cmd](../offline_dev/tools/patrix_build_env.cmd)：发现 MSVC 和 Windows SDK，准备 x86 环境。
- [tools/test.cmd](../offline_dev/tools/test.cmd)：顺序编译并执行九套 C++ 单测。
- [.github/workflows/build.yml](../.github/workflows/build.yml)：Windows x86 构建与测试 CI。

仓库中保留了部分 QA 辅助源码用于复现和开发，是否启用由构建宏及对应入口决定。常规构建脚本不会启用隔离测试宏。Python 属于原开发工程的分析与自动化工具，不是这里的服务端运行时。

## 提交与问题定位

建议使用中文提交标题，说明修改模块和实际行为，例如“文档：完善客户端部署与局域网联机说明”。保持运行逻辑改动与纯文档 / 展示资源改动分开。

问题报告应包含客户端版本、提交号、模式与地图、单机或联机、房主或加入者、复现步骤、期望与实际结果。修改运行逻辑后至少运行相关单测，并明确区分单测、隔离实机观察、同机 LAN 和跨机器验收。

## 发布命名约定

GitHub Releases 的标题统一使用英文格式 `Patrix.Server v<major>.<minor>`，当前版本为 `Patrix.Server v1.0`；后续按版本递增，例如 `Patrix.Server v1.1`。标题不附加日期或源码类型说明，版本内容与验证结果写在发布说明中。

已有标签和下载附件不因标题调整而重建，以保持既有链接和文件校验值稳定。新建版本时，标题、版本号与实际发布内容应一致。
