# Athena 历史将领演示

将本目录的 `mod/` 合并到安装了本版 Athena 和 V2Extend 的维多利亚 2 3.04 汉化版目录。运行 `AthenaLauncher.exe -mod=mod/AthenaHistoricalLeaders.mod`，在 1836 年选择俄国。演示包含两位虚构军官和一位原版开局将领。肖像使用游戏自带资源。

## 在一月暂停时测试

1. 在政治面板执行 **审阅陆海军任命书**，在事件 `981617` 中选择 **签署两封任命书**。若事件尚未弹出，向前走一天再暂停。选择暂缓则可以再次发起任命。
2. 打开军事面板。陆军将领奥尔洛夫（`RUS_ORLOV`）出生于 1795 年 1 月 7 日，开局 40 岁，1 月 7 日满 41 岁。海军将领索科洛夫（`RUS_SOKOLOV`）在任命时为 38 岁。
3. 执行 **更新奥尔洛夫的肖像与特质**。奥尔洛夫的肖像从 `russian_general_0` 换成 `russian_general_1`，背景改为 `innovative_tactician`，个性保留 `audacious`。决议设置国家标记 `athena_hl_profile_updated`，解锁后续的日期、叛变和投奔决议。建议此时另存，以便比较不同分支。
4. 可选择 **演示：将两人的死亡日期提前**，将两人的死亡日期分别改为 1836 年 2 月 1 日和 2 月 8 日。若跳过这一步，两人会保留预设中的 1861 年和 1868 年死亡日期。
5. 仍在一月时执行 **奥尔洛夫倒向叛军** 与 **索科洛夫投奔法国**。两人离开俄军，原部队不随行。仅当两人均在世且已分别属于 `REB` 和 `FRA` 时，才会出现 **核对两人的去向**。
6. 如果选择了第 4 步，读档或继续运行至 2 月 8 日。两人都去世后会出现 **封存两位指挥官的档案**。原任命决议不会重复出现。

若要测试按姓名移除，读取第 3 步的存档，执行 **演示：立即处死两位指挥官**。这条分支会立即结束两人的生命。它需要两人都在俄军名册中。

## 直接使用原版任命命令

将姓名、肖像、年龄和特质放在 [预设文件](mod/AthenaHistoricalLeaders/common/historical_leaders/athena_officers.txt) 内后，事件选项只需给出预设 ID。

```txt
define_general = { historical_id = RUS_ORLOV }
define_admiral = { historical_id = RUS_SOKOLOV }
```

如需按姓名移除将领，使用 `kill_leader_name = "阿列克谢·奥尔洛夫"`。姓名要与游戏中的名字一致，包含中间的间隔号。含中文的事件和决议文件应保存为 GBK。

## 让原版将领先投奔外国再叛变

这条分支独立于任命事件。1836 年以俄国开局，执行 **帕斯克维奇投奔法国**，另存后以法国载入该存档，执行 **帕斯克维奇在法国叛变**。两次转移的都是将领本人，部队留在原属国。决议只对玩家开放。

```txt
# 俄国决议
potential = { tag = RUS ai = no has_leader_named = "Ivan Paskevich" }
effect = { defect_leader = { name = "Ivan Paskevich" target = FRA } }

# 法国决议
potential = { tag = FRA ai = no has_leader_named = "Ivan Paskevich" }
effect = { rebel_leader = { name = "Ivan Paskevich" } }
```

原版将领和随机生成的将领都能按 `name` 或 `leader_id` 指定，无需另建预设。若本国有同名将领，请使用该局存档里的将领数字 ID，例如 `rebel_leader = { leader_id = 1234 }`。将示例数字换成实际值。每条效果只选一种定位方式。

## 把专属特性排除在随机生成之外

演示已经在 [athena_officers.txt](mod/AthenaHistoricalLeaders/common/leader_trait_rules/athena_officers.txt) 标记了原版的 `audacious`（鲁莽）和 `cartographer`（地图绘制者）。在军事面板用原版按钮提拔新陆军、海军将领时，这两项不会被随机抽到。事件任命时，奥尔洛夫和索科洛夫仍能分别获得指定的性格和背景。旧档中已有的特质保持原样。

也可以在自己的 Mod 中直接编辑 `common/traits.txt`，在需要保留给指定将领的性格或背景内部加入 `special = yes` 或 `random = no`。在 `V2Extend.log` 中搜索 `leader_pool` 可以检查两组被排除的数量。

如需新增专属个性，将 [示例片段](instructions/personality_fragment.txt) 插入 `personality` 组内。把下列预设和决议文件里的 `audacious` 都改为 `athena_vanguard`，再重启测试。始终保留 `no_personality` 和 `no_background` 为各组首项。

## 脚本位置

- [将领预设](mod/AthenaHistoricalLeaders/common/historical_leaders/athena_officers.txt) 使用 UTF-8。
- [任命事件](mod/AthenaHistoricalLeaders/events/athena_officers.txt)、[决议与条件](mod/AthenaHistoricalLeaders/decisions/athena_officers.txt)、[中文本地化](mod/AthenaHistoricalLeaders/localisation/athena_officers.csv) 使用 GBK。
