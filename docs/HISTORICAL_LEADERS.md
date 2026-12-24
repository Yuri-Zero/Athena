# 历史将领与专属特质

适用于维多利亚 2 3.04 汉化版和 Athena 的 **V2Extend 0.17.1**。原版的 `define_general` 和 `define_admiral` 可以直接指定肖像、生卒日期和特质。开局已有、原版事件任命和随机提拔的将领也能更换肖像、调整特质、指定死亡日期、叛变或投奔外国。

## 只让指定将领获得某项特质

如果只想把已有特质移出随机池，在 Mod 的 `common/leader_trait_rules/only_officers.txt` 中写入以下内容即可。可以保留原来的 `common/traits.txt`。

```txt
personality = {
    audacious = { special = yes }
}
background = {
    cartographer = { random = no }
}
```

`special = yes` 和 `random = no` 等效，任选一种。这个例子把性格 `audacious` 和背景 `cartographer` 排除在随机池之外。

- 在军事面板用原版“提拔新将领”按钮时，新将领不会随机获得这两项特质。自动招募和海军重抽也遵守同一规则。
- 事件或决议仍能显式授予这些特质。旧存档和已登场将领原有的特质保留。
- 提示框沿用原版的“背景”和“特性”两栏，不额外追加英文键名。
- 该规则按特质键生效。若想让某人独享一个特质，只在该人物的预设或相关事件中引用它。

例如，在国家事件的 `option`、`immediate` 或决议的 `effect` 中直接使用原版效果。汉化版事件、决议和本地化 CSV 使用 GBK 编码。

```txt
define_general = {
    name = "尼古拉·沃尔科夫"
    personality = audacious
    background = war_college
}
define_admiral = {
    name = "伊万·彼得罗夫"
    personality = brilliant
    background = cartographer
}
```

### 新增专属特质

从 V2Extend 0.17.1 起，可以在 Mod 的 `common/leader_traits/*.txt` 中添加新的性格与背景。例如，拿破仑 Mod 使用以下定义。

```txt
personality = {
    athena_napoleon_austerlitz = {
        special = yes
        attack = 3
        morale = 0.20
    }
}
background = {
    athena_napoleon_grande_armee = {
        special = yes
        attack = 1
        defence = 2
        organisation = 0.15
        speed = 0.10
    }
}
```

文件可以只写一个组。插件按文件名顺序把新条目追加到对应的原版组末尾。`common/traits.txt` 的原有条目和顺序保持不变。名称须唯一，遇到重复键或无效块时会跳过该文件，并在 `V2Extend.log` 中说明原因。

在本地化 CSV 中给两个键分别设置中文名“奥斯特里茨的太阳”和“大军团统帅”。在 `define_general`、`define_admiral` 或 `set_leader_traits` 中按键名指定即可。自定义特质也可以沿用 `common/traits.txt` 的写法，务必保留各组首项 `no_personality` 和 `no_background`。请勿对这两个默认项设置排除标记。

`common/leader_trait_rules/` 只用于排除已有特质。各文件中的排除规则会合并。若希望某个特质重新进入随机池，须删除它的全部排除标记并重启游戏。

## 在原版任命效果中设置肖像和日期

无需人物预设也能使用扩展字段。下例任命一位陆军将领，指定肖像、出生日期、死亡日期和初始威望。

```txt
define_general = {
    name = "尼古拉·沃尔科夫"
    personality = audacious
    background = war_college
    portrait = russian_general_2
    birth_date = 1798.3.12
    death_date = 1862.10.4
    prestige = 0.25
}
```

海军将领使用 `define_admiral`，也可以只指定登场年龄。

```txt
define_admiral = {
    name = "伊万·彼得罗夫"
    personality = brilliant
    background = cartographer
    portrait = russian_admiral_1
    age = 41
}
```

## 复用历史人物预设

如果剧情需要跨事件追踪同一名将领，可以给人物分配固定的历史 ID。以下两个虚构人物与[历史将领演示 Mod](../historical-leaders-demo/README.md)一致。

### 1. 建立人物档案

在 Mod 的 `common/historical_leaders/athena_officers.txt` 中写入以下内容，使用 UTF-8 编码。一个文件可以放多位人物。

```txt
RUS_ORLOV = {
    name = "阿列克谢·奥尔洛夫"
    country = RUS
    type = general
    birth_date = 1795.1.7
    death_date = 1861.12.1
    portrait = russian_general_0
    prestige = 0.15
    personality = audacious
    background = war_college
}

RUS_SOKOLOV = {
    name = "维克托·索科洛夫"
    country = RUS
    type = admiral
    age = 38
    death_date = 1868.9.30
    portrait = russian_admiral_0
    prestige = 0.10
    personality = brilliant
    background = cartographer
}
```

等号左侧为历史 ID。ID 区分大小写，长度为 1 至 96 个字符，可包含英文字母、数字、下划线、连字符和点。姓名可以相同，ID 必须唯一。将领改换国家后仍沿用原 ID。

### 2. 让预设人物登场

在事件或决议的国家作用域中，使用 `historical_id` 引用对应预设。下列两条效果分别任命陆军将领奥尔洛夫和海军将领索科洛夫。

```txt
define_general = { historical_id = RUS_ORLOV }
define_admiral = { historical_id = RUS_SOKOLOV }
```

同一个块中明确写出的字段覆盖预设。例如，若剧情需要奥尔洛夫以不同的背景登场，可用下列写法**替换**上面的陆军任命效果。肖像、生卒日期等未填写的字段仍取自预设。

```txt
define_general = {
    historical_id = RUS_ORLOV
    name = "阿列克谢·奥尔洛夫"
    personality = audacious
    background = innovative_tactician
}
```

已有事件可以保留原版写法。省略 `historical_id` 时，若姓名、军种和登场国家只匹配一个预设，插件会自动关联。找不到匹配项或匹配多份预设时，普通原版任命效果保持原来的行为。要区分同名人物，请显式填写 `historical_id`。

### 3. 核对字段

| 字段 | 写法与含义 |
| --- | --- |
| `historical_id` | 用在 `define_general` 或 `define_admiral` 中，引用预设左侧的历史 ID。 |
| `name` | 预设中的必填姓名。通过历史 ID 任命时可直接沿用。 |
| `country` | 预设的可选登场国家，如 `RUS`。限制任命时的当前国家，不限制日后投奔。 |
| `type` | 预设中 `general` 为陆军，`admiral` 为海军。默认 `general`，须与任命效果对应。 |
| `portrait` | 可选。填写肖像文件名或路径，省略时保留游戏选择的肖像。 |
| `birth_date`、`age` | 二选一。前者指定生日，后者按登场日倒推整年。历史人物预设均省略时按登场日 30 岁计算。 |
| `death_date` | 可选。指定死亡日，省略或填 `none` 时沿用原版随机死亡规则。 |
| `personality` | 性格的脚本键。历史人物预设默认 `no_personality`。 |
| `background` | 背景的脚本键。历史人物预设默认 `no_background`。 |
| `prestige` | 初始威望，范围 0 到 1，最多三位小数。如 `0.25` 表示 25%。 |

## 指定当前国家的将领

以下五条效果共用同一种查找方式。`set_leader_traits`、`set_leader_portrait`、`set_leader_death_date`、`rebel_leader` 和 `defect_leader` 每次使用时，需从 `id`、`name`、`leader_id` 中选一个字段指定目标。

| 选择方式 | 示例 | 查找规则 |
| --- | --- | --- |
| 历史人物 ID | `id = RUS_ORLOV` | 使用任命时关联的历史 ID。 |
| 完整姓名 | `name = "Prince Vasilchikov"` | 在当前国家名单中精确匹配。找不到或有重名时不执行。 |
| 原版编号 | `leader_id = 123` | 使用当前存档中该将领的原生编号，适合区分同名将领。不同存档的编号可能不同。 |

开局已有、原版事件任命或随机提拔的将领都能通过 `name` 或 `leader_id` 指定。以下例子中的 `123` 为占位编号，使用时请替换为实际值。姓名匹配忽略首尾空格和制表符，姓名中间的空格及拼写须与游戏记录一致。这条空白处理规则也适用于 `kill_leader_name`。

### 调整特质

每名将领各有一个性格槽和一个背景槽。`set_leader_traits` 至少要指定一项，未填写的槽保持原状。以下三行是独立示例。

```txt
set_leader_traits = { id = RUS_ORLOV background = innovative_tactician }
set_leader_traits = { name = "Prince Vasilchikov" personality = audacious }
set_leader_traits = { leader_id = 123 personality = brilliant background = cartographer }
```

如果已按上文添加自定义特质，可在事件中同时授予两项。

```txt
set_leader_traits = {
    id = RUS_ORLOV
    personality = athena_napoleon_austerlitz
    background = athena_napoleon_grande_armee
}
```

写 `personality = no_personality` 或 `background = no_background` 可恢复相应的默认项。战斗效果采用 `traits.txt` 中的原版修正。

### 更换肖像

把自定义 DDS 文件放入 Mod 的 `gfx/interface/leaders/`。例如放入 `gfx/interface/leaders/rus/orlov.dds` 后，`portrait` 可以填 `"rus/orlov"` 或 `"gfx/interface/leaders/rus/orlov.dds"`。建议使用英文文件名，尺寸和格式参照游戏同目录的将领图片。`no_leader` 是游戏保留名。更换肖像时若文件缺失、路径越界或 DDS 无效，原图保持不变。

```txt
set_leader_portrait = { id = RUS_ORLOV portrait = russian_general_1 }
set_leader_portrait = { name = "Prince Vasilchikov" portrait = russian_general_2 }
```

### 年龄与死亡日期

日期写成 `年.月.日`。游戏每年 365 天，2 月固定 28 天。将领在生日当天增长一岁。上例中的奥尔洛夫在 1836 年 1 月 1 日为 40 岁，1 月 7 日满 41 岁。登场日早于出生日期或已到指定死亡日时，历史人物无法登场。已在名单中且没有出生记录的原版将领也能指定死亡日期，提示框只显示已知信息。

| 效果 | 结果 |
| --- | --- |
| `set_leader_death_date = { id = RUS_ORLOV death_date = 1870.5.1 }` | 改定死亡日期。到期前阻止原版随机死亡，到期时移除将领。 |
| `set_leader_death_date = { leader_id = 123 death_date = 1840.7.1 }` | 按当前国家的原版编号指定死亡日。指定今天或过去的日期会立即生效，早于已知出生日期的值无效。 |
| `set_leader_death_date = { name = "Prince Vasilchikov" death_date = none }` | 取消指定日期及随机死亡保护。 |

若剧情要求一位将领立即死亡，沿用 `kill_leader_name = "阿列克谢·奥尔洛夫"`。这条效果按姓名查找当前国家的将领，遇到重名时会处理名单中的第一位。请先核对目标。

### 叛变与投奔外国

在将领**当前所属国家**的作用域中执行。将领会卸任原部队的指挥职务，部队仍属于原国家。已关联的历史 ID 和人物经历保留。

| 效果 | 结果 |
| --- | --- |
| `rebel_leader = { name = "Ivan Paskevich" }` | 按姓名让将领转入叛军 `REB`。请核对当前存档中的完整姓名。 |
| `rebel_leader = RUS_ORLOV` | 按历史 ID 让奥尔洛夫叛变，等同于 `rebel_leader = { id = RUS_ORLOV }`。 |
| `defect_leader = { leader_id = 123 target = FRA }` | 按原版编号让将领投奔法国。目标须为另一国家，转入 `REB` 请使用 `rebel_leader`。 |
| `defect_leader = { id = RUS_SOKOLOV target = FRA }` | 让索科洛夫投奔法国。后续调整他的肖像或特质时须在法国作用域中执行。 |

## 条件查询

| 条件 | 查询范围 |
| --- | --- |
| `has_leader_named = "Prince Vasilchikov"` | 检查当前国家名单中能否按完整姓名找到唯一一名将领，适用于原版和随机将领。 |
| `has_historical_leader = RUS_ORLOV` | 当前国家拥有这名在世的历史将领。 |
| `historical_leader_exists = RUS_SOKOLOV` | 全局查询这名历史将领是否仍在世，允许用 `country` 限定当前归属。 |
| `historical_leader_has_appeared = RUS_ORLOV` | 这局游戏中是否曾登场，包括已经死亡、叛变或投奔外国的人物。只接受历史 ID。 |

`has_historical_leader` 和 `historical_leader_exists` 还支持块形式。块内各条件需要同时满足。`age` 为年龄下限，`max_age` 为年龄上限，两者均包含边界值。还可按 `type`、`personality`、`background` 精确匹配，或通过 `rebelled`、`defected` 的 `yes` / `no` 检查过往经历。

```txt
historical_leader_exists = {
    id = RUS_SOKOLOV
    country = FRA
    type = admiral
    age = 35
    max_age = 60
    defected = yes
}
```

上例要求索科洛夫当前在法国海军服役，曾投奔外国，且年龄在 35 至 60 岁之间。为了让任命决议只出现一次，可在 `potential` 中使用 `NOT = { historical_leader_has_appeared = RUS_SOKOLOV }`。将领离开俄国后，仅检查俄国当前是否拥有他会使旧决议重新出现。

## 存档与检查

原版将领数据由游戏保存。V2Extend 将历史 ID 和扩展信息写在同一个 `.v2` 文件尾部的 `# athena_leader_v2` 注释中。备份、转移或处理存档时请保留这些注释。每个历史 ID 在同一局中只能登场一次，人物死亡后也不能再次任命同一 ID。

修改预设、肖像或特质后请重启游戏。可用以下步骤检查。

1. 用原版按钮提拔陆军和海军将领，核对专属特质是否被排除。在 `V2Extend.log` 中搜索 `leader_pool`，查看两组被排除的数量。
2. 在 1836 年以俄国执行任命事件，打开军事面板检查两位将领的肖像及原版背景、特性说明。将鼠标移到将领头像上，查看年龄和死亡日期。
3. 更换奥尔洛夫的肖像和背景，让索科洛夫投奔法国。另存游戏，重新读档，检查肖像、特质和归属。在日志中搜索 `historical_leader` 检查效果处理记录。
4. 测试到期死亡时，可在副本中把日期设为次日，推进一天，再用“仍在世”和“曾登场”两个条件分别验证。
