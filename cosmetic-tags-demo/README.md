# Athena Cosmetic Tags 演示

需要维多利亚 2 3.04 汉化版和已启用的 V2Extend 0.16.1。将本目录下的 `mod/` 合并到游戏目录，选择 **Athena Cosmetic Tags** 并通过 Athena 启动。也可以在游戏目录运行 `AthenaLauncher.exe -mod=mod/AthenaCosmeticTags.mod`。

## 验证地图国名与剧本切换

1. 在 1836 年剧本中选择俄国，保持暂停。切到政治地图，缩小到能看见“俄罗斯帝国”大字的比例。
2. 执行决议 **采用苏联外观**，关闭政治面板。顶栏和地图大字应立即变为“苏维埃社会主义共和国联盟”，国旗和领土颜色也应改变。此时仍能使用限定 `tag = RUS` 的决议。另存一份游戏，供第 4 步使用。
3. 保持暂停，执行 **仅使用俄罗斯联邦国名**。地图大字应变为“俄罗斯联邦”，国旗、形容词和颜色恢复默认值。再执行 **恢复默认国家外观**，确认地图大字变回“俄罗斯帝国”。
4. 重启游戏，在选国界面加载第 2 步的存档，确认苏联外观恢复。直接点回 1836 年剧本，确认国名、国旗和领土颜色恢复为剧本默认值。再选俄国开局，确认地图显示“俄罗斯帝国”，**采用苏联外观** 再次可用。

预设在 [athena_demo.txt](mod/AthenaCosmeticTags/common/cosmetic_tags/athena_demo.txt)，示例决议在 [athena_cosmetic.txt](mod/AthenaCosmeticTags/decisions/athena_cosmetic.txt)。演示直接引用游戏已有的 `gfx/flags/RUS_communist.tga`，没有附带旗图。预设文件使用 UTF-8，汉化本地化 CSV 使用 GBK。
