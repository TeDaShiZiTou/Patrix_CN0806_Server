# Patrix_CN0806_Server

面向《纸客帝国》中国大陆服 v1.8「女神之怒」客户端的 Windows C++ 模拟服务端及客户端适配层。

本仓库是 **2026-12-05（香港日期）源码快照**，不是游戏客户端或可直接运行的整合包。原版程序、DLL、地图、贴图、音乐、解包素材、个人存档及账号数据均不包含。运行游戏需自行准备合法取得且版本匹配的客户端。

## 实现与目录

- offline_dev/lan/server.cpp：C++ LAN 服务端入口；大厅、房间、聊天、社交、邮件、战队与对局同步。使用 Winsock 网络和 Windows SQLite 恢复存储。
- offline_dev/src/：C++ 启动器、本地后端、原生客户端适配、PVP/PVE AI、战斗、显示与输入修复；并非所有游戏逻辑都运行在 LAN 服务端上。
- offline_dev/tools/：C++ 单元测试和构建工具。服务端不是 Python 实现；本地开发工程中的 Python 主要用于测试、分析和打包，机器专用脚本未收录。
- offline_dev/resources/：文本资源定义与本地说明 HTML，不包含原版美术及解包资源。

## 构建

要求 Windows 10/11、Visual Studio 2022 或 Build Tools（Desktop development with C++、MSVC x86/x64）、Windows 10/11 SDK。目标为 **x86 / C++17**。使用 x86 Native Tools Command Prompt，或让脚本通过 vswhere 查找工具链。

从仓库根目录执行：

1. 仅服务端：offline_dev/build_lan.cmd
2. 全部源码程序：offline_dev/build.cmd
3. 九套独立 C++ 单测：offline_dev/tools/test.cmd

产物位于 build/bin/，测试产物位于 build/tests/；不覆盖原游戏。上述构建与正式运行不依赖 Python。

## 运行

运行 build/bin/PatrixLanServer.exe --port 31415。默认 TCP/UDP 端口为 31415。只在可信局域网开放所需防火墙端口，不要未经安全评估直接暴露到互联网。邮件、战队和恢复状态默认写入程序旁的 RebornData/LanMail；该目录不要提交到 Git。

客户端适配入口需与匹配的原版客户端文件放在同一目录。构建成功不等于单靠本仓库就能启动游戏。原生 RVA 与结构偏移只适用于匹配版本。详见 [BUILDING.md](BUILDING.md)。

## 当前修复与验证范围

源码包含原生 PVE 六项选图/难度映射、复活分区同步和地面/墙体/落脚足迹校验、PVP 死亡动画交接、道具模式映射、AI 导航/道具使用、仅对局无边框全屏等现有实现；本次整理不改写运行逻辑。

既有原生工程观察使用隔离 QA 构建，exact_release_native_verified=false。物理前台、跨机器 LAN、多小时稳定性、自然 PVE 通关仍未全部验收，不宣称 AI 可独立自然通关。源码发布的编译和单测结果以实际执行及 GitHub Actions 为准。

## 权利边界

不包含原版客户端、资源、用户数据或逆向数据库。未擅自为既有代码附加 MIT/GPL 等新许可证；可见源码不等于拥有无限制再许可或商业使用权。原游戏及第三方内容权利归各自权利人。详见 [NOTICE.md](NOTICE.md)。
