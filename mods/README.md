# Windows 11 中国节假日与调休

本仓库在 Windhawk 主程序旁保留了 [农历与节假日日历插件源码](chinese-holiday-calendar.wh.cpp)。插件在任务栏日历的日期下方显示节日名称和补班提示。克隆仓库或构建原版主程序不会自动安装、启用插件或订阅日历。

## 在任务栏日历中显示调休

1. 在 Windows 11 中打开「设置 → 时间和语言 → 日期和时间」，将「在任务栏中显示其他日历」设为「简体中文（农历）」。
2. 在 Windhawk 中选择一种方式启用插件，避免同时运行两个副本。
   - **使用本仓库版本**。在 Windhawk 的插件编辑器中新建本地插件，用 [完整源码](chinese-holiday-calendar.wh.cpp) 替换模板，保存、编译并启用。
   - **使用社区发布版**。在 Windhawk 中搜索 [Lunar & Holiday Calendar](https://windhawk.net/mods/chinese-holiday-calendar)，核对作者为 `dcsmf` 后安装。社区版本可能与仓库内的版本不同。
3. 在插件设置的「数据来源」中填写带有 `（休）` 和 `（班）` 标记的 ICS 订阅地址，保存设置。默认地址为空，填写后默认每 24 小时刷新一次。插件作者给出的第三方订阅示例为 `https://holiday.ailcc.com/api/holiday/ics`。使用前请确认你信任该服务，放假安排以国务院办公厅通知为准。
4. 点击任务栏时钟，翻到订阅覆盖的节假日月份。按默认规则，放假日显示蓝色节日名，调休上班日显示红色「补班」。如没有标记，请检查农历行是否开启、订阅是否可访问、对应年份是否已有数据。

## 源码与更新

| 项目 | 记录 |
| --- | --- |
| 上游插件 | [ramensoftware/windhawk-mods 中的原始文件](https://github.com/ramensoftware/windhawk-mods/blob/e7a09ebf5fe30a8385441d1fa34ea4ccc77983da/mods/chinese-holiday-calendar.wh.cpp) |
| 作者与版本 | [dcsmf](https://github.com/dcsmf) · 1.0 |
| 插件 ID | `chinese-holiday-calendar` |
| 许可证 | [GPL-3.0-only](../LICENSE)，保留文件头及源码中的署名 |
| Git 文件对象 ID | `a7ff61a54a368aff16b5be33524249b462ad9209` |

主程序可从 [ramensoftware/windhawk](https://github.com/ramensoftware/windhawk) 同步。插件是单独保存的源码副本。更新时对照[上游最新版](https://github.com/ramensoftware/windhawk-mods/blob/main/mods/chinese-holiday-calendar.wh.cpp)检查差异，更新文件和上表中的版本、提交链接及文件对象 ID。可在仓库根目录运行 `git rev-parse HEAD:mods/chinese-holiday-calendar.wh.cpp` 核对已提交的文件对象 ID。
