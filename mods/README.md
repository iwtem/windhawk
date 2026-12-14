# 中国放假与补班（离线）

这个分支保留 Windhawk 主程序源码，只收录一个[离线日历插件](china-holidays-offline.wh.cpp)。放假日有浅粉色底和「休」角标，补班日带灰蓝色「班」角标。保留 Windows 自带的农历、节日和节气。插件不下载数据，也不读取私人日历。

## 使用托盘便携版

按[使用说明](../offline/使用说明.txt)完整解压并运行 ChinaCalendar.exe。插件已预置，登录时启动默认关闭。修改年度数据后按[构建说明](../offline/README.md)重新打包。

## 单独使用插件源码

1. 在 Windows 11 x64 的「设置 → 时间和语言 → 日期和时间 → 在任务栏中显示其他日历」中选择「简体中文（农历）」。
2. 使用已配置开发工具的 Windhawk，通过本地插件编辑器新建插件。离线版原生管理界面已内置日历模板。若编辑器显示其他模板，请粘贴 [china-holidays-offline.wh.cpp](china-holidays-offline.wh.cpp) 的完整内容，保存并编译。若已启用社区原版，先停用原版以避免两个插件同时改写文字。
3. 启用本地插件后点击任务栏时钟。可用 2027 年 1 月 31 日、2 月 5 日、2 月 14 日分别检查「班」「休」「班」。切换月份后，再检查普通日期和停用插件后的系统显示。

构建主程序不会自动启用这个插件。若已有同 ID 的本地插件，请直接编辑它，避免生成带数字后缀的副本。插件有独立 ID `china-holidays-offline`。打包时只选择这个文件，主程序的联网行为见[主程序离线说明](OFFLINE.md)及[安全审查记录](REVIEW.md)。

## 年度数据

| 依据 | 放假天数（含连休） | 补班天数 |
| --- | ---: | ---: |
| [2026 年，国办发明电〔2025〕7号](https://www.beijing.gov.cn/cs/gncs/zcwj/202603/t20260327_4568275.html) | 33 | 6 |
| [2027 年，国办发明电〔2026〕10号](https://www.dxh.gov.cn/ZWGK/zc_zwgk/ZFWJ/TZGG/202611/t20261106_2875104.shtml) | 29 | 5 |

后续年份按国务院办公厅当年的通知手动维护。先在插件开头的 `kSchedule` 数组按日期顺序追加区间，每行的开始和结束日期都计入，跨月拆行。补班日单独写一行，起止日期相同，名称固定为「补班」。再把通知里的假期起日、天数和补班日填入 [check_calendar.py](check_calendar.py) 的 `BULLETINS`，补充本表来源并更新插件版本。

在仓库根目录运行 `python -B mods/check_calendar.py -v`。通过后重新编译并启用更新后的本地插件。校验只需 Python 3.9 或更高版本，运行插件本身不依赖 Python。

## 来源和许可

基于 dcsmf 的 [Lunar & Holiday Calendar 1.0](https://github.com/ramensoftware/windhawk-mods/blob/e7a09ebf5fe30a8385441d1fa34ea4ccc77983da/mods/chinese-holiday-calendar.wh.cpp) 修改，保留原作者和复用代码署名，按 [GPL-3.0-only](../LICENSE) 发布。原版在本仓库提交 `65da2f3` 中保留。
