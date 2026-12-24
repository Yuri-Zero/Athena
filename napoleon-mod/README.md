# 灰大衣归来 · 拿破仑 1836

> 天刚亮，哨兵拦住了一位穿灰大衣的老人。老人没带通行证，倒是认出了哨兵肩上的团号。

这是一个架空历史 Mod。假如圣赫勒拿岛传来的死讯是一场骗局，年过六旬的拿破仑还愿意为法国领兵吗？

## 开始游戏

1. 退出游戏。将 **Athena-Napoleon-1836.zip** 中的全部内容解压到《维多利亚 2》3.04 汉化版根目录。确认 `Play-Napoleon.cmd` 与 `v2game.exe` 并排。包内附有 Athena 和 V2Extend 0.17.1。已有其他版本的 Athena 时，可先备份同名程序文件。
2. 双击 `Play-Napoleon.cmd`。首次启动时若缺少 `Athena.ini`，启动脚本会创建默认配置。已有配置保持不变，请确保 `[Athena]` 下的 `Enabled=yes` 和 `[Plugins]` 下的 `V2Extend.dll=yes` 均已开启。
3. 选择 1836 年的法国，在**政治 → 决议**中执行 **召回拿破仑·波拿巴**。将领立即入册。若《灰大衣又回来了》尚未弹出，可让日期前进一天。
4. 打开军事面板查看头像和属性，选中一支陆军，将指挥官换成拿破仑。他不会自动替换现任指挥官，也不会改变法国的国名、政府或执政党。

已有新版 Athena 的玩家也可只复制 `mod` 目录并执行以下命令。

```bat
AthenaLauncher.exe -mod=mod/AthenaNapoleon.mod
```

## 拿破仑·波拿巴

拿破仑在 1836 年 1 月 1 日为 66 岁，初始威望为 80%。回归决议只对玩家控制的法国开放，最迟可在 1850 年 12 月 31 日执行。每局限一次。人物的出生日期为 1769 年 8 月 15 日，架空死亡日期设为 1851 年 5 月 5 日。到期前不会随机病逝，脚本仍可提前结束其服役。

| 专属特质 | 类型 | 特质本身的加成 |
| --- | --- | --- |
| 奥斯特里茨的太阳 | 性格 | 攻击 +3，士气 +20% |
| 大军团统帅 | 背景 | 攻击 +1，防御 +2，组织度 +15%，速度 +10% |

军事面板还会计入原版威望效果。两项特质均设有 `special = yes`，正常提拔的陆军与海军将领无法随机抽到。Mod 内只有拿破仑被授予这两个特质。

## 脚本与美术

下面的路径均相对于 `mod/AthenaNapoleon/`。

- [任命决议](mod/AthenaNapoleon/decisions/athena_napoleon.txt)直接使用原版 `define_general`，历史 ID 为 `FRA_NAPOLEON`。
- [独立特质定义](mod/AthenaNapoleon/common/leader_traits/athena_napoleon.txt)由 V2Extend 0.17.1 启动时加载，不覆盖游戏的 `common/traits.txt`。
- [回归事件](mod/AthenaNapoleon/events/athena_napoleon.txt)的编号是 `981815`，中文文本见[本地化文件](mod/AthenaNapoleon/localisation/athena_napoleon.csv)。含中文的决议及 CSV 请保存为 GBK。
- [军官肖像](mod/AthenaNapoleon/gfx/interface/leaders/athena_napoleon.dds)为 32×40 DDS，[军帐插画](mod/AthenaNapoleon/gfx/pictures/events/athena_napoleon_return.tga)为 521×203 TGA。两张图均为此次制作生成的原创画面。

本 Mod 使用独立的 `AthenaNapoleon` 用户目录。继续这局游戏时请保持 Mod 启用。排查加载问题时，在游戏根目录的 `V2Extend.log` 中查找 `V2Extend 0.17.1` 和 `leader_pool: appended`。出现 `FRA_NAPOLEON -> FRA` 表示将领已生成。
