# Windows 11 x64 离线日历构建

在本机用 PowerShell 7 运行以下命令。仅需 F 盘源码及同级的 Windhawk-OfflineBuild 工具目录，路径可用 -Kit 参数指定。

```powershell
Set-Location F:\Project\Personal\Windhawk
pwsh.exe -NoProfile -File .\offline\rebuild.ps1
```

脚本复制当前工作区的 app、engine、shared 和 mods 源码，在工具目录下新建 builds\时间戳，依次编译主程序、32 位和 64 位引擎、64 位日历插件及原生查看窗口，检查导入表并生成 Windhawk-Calendar.zip。每次构建独立保存，不覆盖此前的包。脚本不安装程序、不启动引擎、不修改全局 PATH。

## 依赖

本机独立工具目录含 MSVC 14.44.35207、ATL、Windows SDK 10.0.26100.0、WTL 10.1.0 和原作者 windhawk-mods 仓库 .vscode/windhawk_headers_1.7.3 下的三个头文件。工具目录仅在本机使用，不打入便携包。打包版没有 Rust、Node、WebView2、在线编辑器或插件市场依赖。仓库其余目录保留完整源码，不要改用上游安装包替换构建结果。

原生窗口与日历插件共用 mods/china-holidays-offline.wh.cpp 中的 kSchedule。表中加入新年份后重新编译。窗口目前按每年最多 13 行排版，若新增年份的条目多于 13 行，请同步调整 calendar-window.cpp。mods/check_calendar.py 的核验日期需随年度通知更新。

## 检查

```powershell
python -B -m unittest discover -s mods -p "check_*.py" -v
```

完整解压产物后，windhawk.exe -run-ui 仅打开本机查看窗口，windhawk.exe -check-for-updates 应直接返回。无参数启动 windhawk.exe 会启动后台引擎并影响系统进程。在隔离的 Windows 11 环境中测试真实日历，分别在禁网和允许网络并记录出站请求的条件下检查启动、切月、休眠恢复和退出。查看窗口只反映静态配置。只读导入表检查、网络连接采样均无法排除瞬时请求或系统组件代发请求。
