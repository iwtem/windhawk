# 中国调休日历 · Windows 11 x64 托盘版

完整解压 ChinaCalendar.zip，运行 **ChinaCalendar.exe**。点击托盘图标可启停日历标记、选择登录时启动或退出。首次使用请按[使用说明](使用说明.txt)打开系统农历，退出其他 Windhawk 实例。

## 构建

在仓库根目录用 PowerShell 7 执行以下命令。

```powershell
python -B -m unittest discover -s mods -p "check_*.py" -v
pwsh.exe -NoProfile -File .\offline\rebuild.ps1
```

默认工具目录为仓库同级的 Windhawk-OfflineBuild，也可用 `-Kit` 指定。需要 MSVC 14.44.35207、ATL、Windows SDK 10.0.26100.0、WTL 10.1.0 和上游 windhawk-mods 仓库 .vscode/windhawk_headers_1.7.3 下的三个头文件。脚本在工具目录的 `builds\时间戳` 中独立构建并生成 ChinaCalendar.zip，不安装程序或修改系统启动项。

## 组成

- [calendar-tray.cpp](calendar-tray.cpp) 提供隐藏消息窗口和托盘菜单。复用 Windhawk 的单实例互斥量，资源管理器重启时重新注册图标。登录启动默认关闭，仅在用户选择时写入当前用户 Run 键的 ChinaCalendar 值。
- [calendar.h](calendar.h) 复用 EngineControl 和 StorageManager。标记开关保存在 `Data\Engine\Mods\china-holidays-offline.ini` 的 Disabled 字段。停用后保留现有引擎会话，让它响应配置变化并卸载日历插件，同时停止轮询新进程。以停用状态启动时不会加载引擎。退出托盘程序会结束会话。
- [stage.ps1](stage.ps1) 打包 x64 引擎和[日历插件](../mods/china-holidays-offline.wh.cpp)。引擎的 `Data\Engine\settings.ini` 默认排除所有进程，只放行 ShellExperienceHost.exe 和 ShellHost.exe。配置缺失时托盘程序拒绝启动。
- 便携包不编译完整 Windhawk 主程序、查看窗口、服务或管理界面，运行时无需 Rust、Node、Python 或 WebView2。年度数据的维护步骤见[插件说明](../mods/README.md)。

## 验证范围

构建脚本在独立副本中运行[控制器测试](calendar-test.cpp)。测试使用模拟引擎和临时 INI，检查启停、重启、退出、登录启动项的写入与移除、异常配置处理。随后核对发布文件数量和导入表，生成 SHA256.txt。测试程序不会打包。

真实日历需在隔离的 Windows 11 x64 环境验收。确认启动无主窗口、重复运行只有一个实例、托盘切换后休班角标出现和恢复、跨月显示、休眠恢复、资源管理器重启和退出。另测登录启动的勾选及取消。若需验证网络行为，分别在断网及记录出站请求的联网环境中测试。导入表和源码检查无法证明运行时没有任何网络请求。
