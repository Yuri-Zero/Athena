# Scripted GUI · AI 按钮策略

这个示例让玩家和 AI 使用同一组 `effects`。奥地利、法国和普鲁士各有三个界面点数，分配给投资或储备。它只修改本国的界面计数，不扣国库资金，不改变部队或人口。

## 运行

1. 将 Athena 主包安装到《维多利亚 2》3.04 汉化版的游戏目录，确认 V2Extend 版本为 0.22.0 或更高。
2. 把示例的 `mod` 目录和 `Athena-GUI-AI.cmd` 放到 `v2game.exe` 旁，双击启动脚本。
3. 新开 1836 年剧本，选奥地利、法国或普鲁士。按 **F8** 打开本国窗口，点击按钮分配点数。三份用尽时两个按钮都会禁用。
4. 让游戏推进，查看游戏目录的 `V2Extend.log`，搜索 `scripted_gui: AI` 和 `allocation.`。另外两国由游戏 AI 控制，无需玩家打开它们的窗口。

AI 每次至多分配一份，成功后至少间隔 30 个游戏日。和平时期投资和储备的相对权重为 3 和 1，战时只允许储备。玩家点击只受点数限制。存档位于独立的 `AthenaGuiAI` 用户目录。

## 脚本

- [窗口和按钮定义](mod/AthenaGuiAI/interface/sg_allocation.gui) 中的 `name` 与逻辑文件里的控件名前缀对应。
- [条件、效果和 AI 策略](mod/AthenaGuiAI/common/scripted_guis/allocation.txt) 中的 `triggers` 控制双方的按钮可用性。`ai` 只增加 AI 的条件、权重和冷却时间。删除整个 `ai` 块即可恢复玩家专用界面。

两个文件都用 UTF-8 保存。修改后完全退出再启动。
