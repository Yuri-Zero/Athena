# Scripted GUI 示例 · 两国委员会

用法国安排一次陆军会操，或用俄罗斯选定铁路勘测的终点。进入地图后，点击左下角的国家专属按钮，也可以按 **F7**。点击「返回」、右上角的 × 或按 Esc 关闭窗口，未批准的方案会保留。其他国家没有这两个入口。

## 运行示例

1. 关闭游戏，把演示包中的文件解压到《维多利亚 2》3.04 汉化版的游戏目录，让 `Play-ScriptedGUI.cmd` 与 `v2game.exe` 位于同一层。如果直接从源码仓库复制示例，请先安装包含 Scripted GUI 功能的 Athena 和 V2Extend。
2. 双击 `Play-ScriptedGUI.cmd`。脚本会通过 AthenaLauncher 加载 `mod/AthenaScriptedGUI.mod`。模组使用独立的 `user_dir = "AthenaScriptedGUI"`。
3. 选择 1836 年剧本中的法国或俄罗斯，进入地图后按 F7。拖动标题栏可以调整窗口位置。把鼠标停在按钮上可以查看费用和结果。

启动脚本只在游戏目录缺少 `Athena.ini` 时复制 `Athena/ScriptedGUI.default.ini`。已有的配置会原样保留。若没有出现入口，请检查原配置中 `[Athena]` 下的 `Enabled=yes` 以及 `[Plugins]` 下的 `V2Extend.dll=yes`。

## 法国 · 秋季演习委员会

![法国陆军部演习日程](preview-fra.png)

点击「步兵操演」或「参谋推演」把科目加入日程。安排第四场后，将鼠标移到右侧日程上滚动滚轮，就可以查看后续场次。点击某一行的「撤回」只会移除那一场。

安排 2 至 6 场、国库至少有 £1,000 时，可以签发演习令。签发会扣除 £1,000，基础奖励为 2 点威望。两类科目都入选可再得 1 点，排满六场再得 1 点。两项奖励可以叠加，最高获得 4 点威望。签发后日程锁定，本局不能重复签发。

## 俄罗斯 · 铁道测绘委员会

![俄罗斯铁道勘测路线](preview-rus.png)

选择勘测终点，金线会标出范围。比较预算和威望后点击「批准拨款」，国库不足时该按钮会变灰。每局只能批准一项方案，拨款只用于测绘，不会直接建成铁路。

| 方案 | 拨款 | 威望 |
| --- | ---: | ---: |
| 南郊试勘 | £500 | +1 |
| 勘至沙皇村 | £1,000 | +2 |
| 全线勘测 | £1,800 | +4 |

## 修改示例

所有示例脚本和词条都采用 UTF-8。可以从下列文件入手。

| 文件 | 可以修改的内容 |
| --- | --- |
| [sg_council.gui](mod/AthenaScriptedGUI/interface/sg_council.gui) | 窗口尺寸、位置、按钮、列表行模板、进度条及快捷键 |
| [sg_council.gfx](mod/AthenaScriptedGUI/interface/sg_council.gfx) | 法国横幅和两个演习缩略图。两帧缩略图共用一张横向图片 |
| [sg_council.txt](mod/AthenaScriptedGUI/common/scripted_guis/sg_council.txt) | 国家限制、可见条件、数组、按钮效果、经费及威望 |
| [sg_council.csv](mod/AthenaScriptedGUI/interface/scripted_guis/sg_council.csv) | 中文标题、按钮文字、悬停提示和变量占位符 |

调试布局和词条时，打开示例窗口后按 F5 可重新读取文件。新增或修改原版条件和效果时，请重启游戏，让原版脚本解析器重新载入它们。完整语法见 [Scripted GUI 开发手册](../docs/SCRIPTED_GUI.md)。

两张预览图由项目的 D3D9 离屏测试生成，国库和日期使用测试数据。法国插画沿用了本项目「拿破仑回归」示例中的原创事件图。
