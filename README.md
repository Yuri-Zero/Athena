# Athena：维多利亚 2 的 Mod 扩展平台

雅典娜（Athena）是为《维多利亚 2》Modder 开发的扩展平台，由鸽王尤里零借助 AI 开发。它通过 Athena 加载器在运行时加载原生插件，为游戏补充事件表现、文本、国家外观、将领和脚本效果等 Mod 接口，不需要改写 `v2game.exe` 或磁盘上的 Mod 脚本。

> **当前版本：V2Extend 0.17.1（2026-12-24）**
>
> 本版新增[历史将领与专属特质](#历史将领与专属特质)；运行时的国名、形容词、国旗和地图颜色统一由 [Cosmetic Tag](#cosmetic-tag-国家外观) 管理，并按真实国家 TAG 随存档保存。本次更新还包括地图国名即时刷新、历史剧本清理和地图字体缺字补充。
>
> **升级提醒：** V2Extend 0.16.0 已移除 `change_country_name` 和 `change_tag_flag` 两个旧脚本关键字，旧脚本请迁移到 Cosmetic Tag。0.15.0 的[旧存档](README-0.15.0.md)仍可读取并恢复其中的自定义国名与国旗。

## 目录

- [安装与启动](#安装与启动)
- [更新速览](#更新速览)
- [历史将领与专属特质](#历史将领与专属特质)
- [Cosmetic Tag 国家外观](#cosmetic-tag-国家外观)
- [动态地名](#动态地名)
- [超事件](#超事件)
- [超事件样式自定义](#超事件样式自定义)
- [按名称杀死将领](#按名称杀死将领)
- [火星兵 sub_unit](#火星兵-sub_unit)
- [自定义效果提示](#自定义效果提示)
- [自定义文本颜色](#自定义文本颜色)
- [按钮声音自定义](#按钮声音自定义)
- [自定义国家政体旗帜](#自定义国家政体旗帜)
- [指定执政党](#指定执政党)
- [在指定地区兴建工厂](#在指定地区兴建工厂)
- [构建与开发](#构建与开发)
- [版本记录](#版本记录)

## 安装与启动

### 支持环境

- Windows 下 32 位的《维多利亚 2》3.04 汉化版。
- 已核验的 `v2game.exe` 的 SHA-256 为 `27116AC6F1C9FD3B8D77EEE7B16A80E4B0BC0844681969AD6C674B8C8FF694B9`；其他版本会跳过扩展初始化。
- 当前插件版本以 `V2Extend.log` 中的 `V2Extend 0.17.1 / 3.04 CN active` 为准。

### 安装

完全退出游戏，将以下文件放到 `v2game.exe` 所在目录，保持目录结构不变：

```text
Victoria 2/
├── v2game.exe
├── AthenaLauncher.exe
├── Athena.dll
├── Athena.ini
└── Athena/
    └── plugins/
        ├── V2Extend.dll
        └── Hello.dll          # 可选示例插件，默认关闭
```

本版不再使用 `d3d9.dll`。升级时保留自己的 Mod 与存档；如果游戏目录里还留有旧版放置的 `d3d9.dll`，请将它删除。只把可信的 x86 插件放进 `Athena/plugins/`，原生 DLL 会以游戏进程权限运行。

### 启动游戏

- 直接运行 `AthenaLauncher.exe`。直接运行 `v2game.exe` 不会加载 Athena。
- 使用独立 `.mod` 时，把参数交给启动器，例如 `AthenaLauncher.exe -mod=mod/AthenaCosmeticTags.mod`。
- 想继续用游戏自带的 `victoria2.exe` 启动器选 Mod：编辑游戏目录里的 `launcher/launcher.cfg`，只把 “Start Victoria 2” 按钮中的 `"arg" = "v2game.exe"` 改为 `"arg" = "AthenaLauncher.exe"`。**不要修改 `dlc_exe`**；原启动器还要用它读取 DLC 列表。
- 使用 Steam 或桌面快捷方式时，要确保最终启动的是 `AthenaLauncher.exe`（或将原启动器指向它），而不是直接启动 `v2game.exe`。

### 配置与日志

游戏根目录的 `Athena.ini` 控制加载器和插件开关，修改后重启游戏：

```ini
[Athena]
Enabled=yes

[Plugins]
V2Extend.dll=yes
Hello.dll=no
```

- `V2Extend.dll` 在列表中启用后，全部扩展功能自动开启，不再读取旧版 `[V2Extend]` 分节中的单独开关。要关闭这些功能，请把该项改为 `no`。
- `AthenaLauncher.log` 记录启动器加载结果，`Athena.log` 记录插件加载结果，`V2Extend.log` 记录扩展功能的启动、执行和排查信息。
- 超事件显示期间可按 **F5** 重读 `v2super.ini` 与贴图；F5 不会重新加载 DLL，修改事件、预设或特质脚本后仍须重启游戏。

### 示例 Mod

| 示例 | 内容 | 位置 |
|---|---|---|
| V2Extend Demo | 超事件、视频、配音与界面样式 | [`dist/mod/V2ExtendDemo`](dist/mod/V2ExtendDemo/) |
| Cosmetic Tag 演示 | 俄国的两套外观预设与三个决议 | [演示说明](cosmetic-tags-demo/README.md) |
| 灰大衣归来 · 拿破仑 1836 | 法国召回拿破仑，附两项独有特质、原创肖像和回归事件 | [Mod 说明](napoleon-mod/README.md) |
| 历史将领演示 | 两位虚构军官、原版将领调任及专属特质 | [演示说明](historical-leaders-demo/README.md) |
| 动态地名演示 | 动态省名/州名与测试事件 | [`dynamic-names-demo`](dynamic-names-demo/) |

## 更新速览

2026-12-24 的更新把 V2Extend 从 0.14.0 推进到 0.17.1：

| 版本 | 今日更新 |
|---|---|
| **0.17.1** | 新增 `common/leader_traits/*.txt`，可在独立文件中添加带战斗修正的性格和背景。详见[拿破仑 Mod](napoleon-mod/README.md)。 |
| **0.17.0** | 新增历史将领与专属特质：可指定肖像、生日或年龄、死亡日期与初始威望，支持历史 ID、按名称/编号调整、叛变、投奔外国、条件查询与存档恢复；随机将领可排除专属特质。详见[历史将领与专属特质](#历史将领与专属特质)。 |
| **0.16.1** | 修复应用、切换或清除外观后地图国名大字未立即刷新的问题；读档后再选历史剧本会恢复剧本默认外观；为 Cosmetic Tag 使用的已知地图字体补充缺失汉字字形。 |
| **0.16.0** | 新增 `set_cosmetic_tag`、`has_cosmetic_tag`、`drop_cosmetic_tag`，统一管理国名、形容词、国旗和地图颜色；**移除** `change_country_name`、`change_tag_flag`；兼容恢复 0.15.0 存档中的旧国名和国旗。 |
| **0.15.0** | 国名/国旗覆盖随 `.v2` 存档保存，读档或重启后按国家 TAG 恢复。专项说明见 [README-0.15.0.md](README-0.15.0.md)。 |

0.15.0 的 `change_country_name` / `change_tag_flag` 写法已由 0.16.0 起移除。迁移时把原来的文本和旗图放进同一预设的 `name`、`flag` 字段，在事件或决议中改用 `set_cosmetic_tag`；原来用 `""` 恢复默认的写法改用 `drop_cosmetic_tag = yes`。具体见 [Cosmetic Tag：旧脚本与存档](#旧脚本与存档)。

## 历史将领与专属特质

V2Extend 0.17.0 扩展了原版的 `define_general` 和 `define_admiral`：

- 任命时可以直接填写 `portrait`、`birth_date` 或 `age`、`death_date` 和 `prestige`；
- 其中被指定了death_date的将领不会随机死亡
- 可以用 `historical_id` 复用历史人物预设，或让姓名、军种和登场国家唯一匹配的旧脚本自动关联；
- 开局已有、原版事件任命或随机提拔的将领，都能按历史 ID、完整姓名或原版编号调整特质、更换肖像、改定死亡日期，或叛变、投奔外国；
- 专属特质可以排除在随机招募池之外，但仍能由预设或事件明确授予。

完整的字段与校验规则、条件块、存档格式和逐项验证步骤见 [历史将领与专属特质](docs/HISTORICAL_LEADERS.md)，可直接运行的示例见 [历史将领演示 Mod](historical-leaders-demo/README.md)。

### 只让指定将领获得某项特质

在 Mod 的 `common/leader_trait_rules/only_officers.txt` 中写入以下内容，即可把已有特质排除出随机池：

```txt
personality = {
    audacious = { special = yes }
}
background = {
    cartographer = { random = no }
}
```

`special = yes` 和 `random = no` 等效，任选一种。也可以直接编辑 `common/traits.txt`，在已有 `personality = { ... }` 或 `background = { ... }` **内部**给对应特质条目加上这个字段。

- 用原版“提拔新将领”按钮、自动招募或海军重抽时，不会随机抽到这些特质；事件或决议仍可明确授予。
- 旧存档和已登场将领原有的特质保留。`common/traits.txt` 与 `common/leader_trait_rules/` 中的排除规则会合并；要让某个特质重新进入随机池，需删除它的全部排除标记并重启游戏。
- 从 0.17.1 起，可在 `common/leader_traits/*.txt` 中新增带战斗修正的性格和背景，游戏启动时会将条目追加到对应组末尾。保留 `common/traits.txt` 中的原有条目，用同名本地化键显示中文名。见[拿破仑专属特质](napoleon-mod/mod/AthenaNapoleon/common/leader_traits/athena_napoleon.txt)。

### 历史人物预设与任命

在 Mod 的 `common/historical_leaders/*.txt` 中写人物预设（UTF-8），一个文件可放多位人物：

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
```

在事件或决议的国家作用域中，用 `historical_id` 任命：

```txt
define_general = { historical_id = RUS_ORLOV }
define_admiral = { historical_id = RUS_SOKOLOV }
```

- 预设可使用的字段：`name`（必填）、`country`、`type`（`general` 为陆军，`admiral` 为海军，默认 `general`）、`portrait`、`birth_date` 或 `age`（二选一）、`death_date`（可写 `none`）、`personality`、`background`、`prestige`。
- `historical_id` 即 `common/historical_leaders/*.txt` 中预设的名字，区分大小写，长度为 1 至 96 个字符，可使用英文字母、数字、下划线、连字符和点；同一 ID 在每局游戏中只能登场一次。
- 不写 `historical_id` 时，只有姓名、军种和登场国家恰好匹配一份预设才会自动关联。同名或同条件有多个预设时请显式填写 `historical_id`；找不到匹配时保持原版任命行为。
- 在 `define_general` / `define_admiral` 块中明确写出的字段会覆盖预设字段；也可以完全不使用预设，直接填写肖像、`birth_date` 或 `age`、`death_date`、`prestige`。历史人物预设省略生日和年龄时按登场日 30 岁计算。
- `prestige` 范围为 0 到 1，最多三位小数；`0.25` 表示 25%。日期写成 `年.月.日`，游戏按每年 365 天计算。

### 修改当前国家的将领

以下五条效果共用同一种查找方式：在效果所在的国家作用域中，从 `id`（历史 ID）、`name`（完整姓名）或 `leader_id`（当前存档里的原版编号）中**选一个**指定目标。`leader_id` 会随存档变化，示例中的 `123` 为占位值，使用时请换成实际编号。

| 效果 | 示例 | 说明 |
|---|---|---|
| 调整特质 | `set_leader_traits = { id = RUS_ORLOV background = innovative_tactician }` | 至少填写 `personality` 或 `background` 之一，未填写的槽保持原状。`no_personality` / `no_background` 恢复该槽的默认项。 |
| 更换肖像 | `set_leader_portrait = { name = "Prince Vasilchikov" portrait = russian_general_2 }` | 可使用原版肖像名，或 `gfx/interface/leaders/` 下的自定义 DDS 路径（可省略该前缀与扩展名）。文件缺失、越界或 DDS 无效时原图不变。 |
| 改定死亡日期 | `set_leader_death_date = { leader_id = 123 death_date = 1840.7.1 }` | 指定日期前阻止原版随机死亡，到期时移除将领；写 `none` 取消指定日期及保护。指定今天或过去的日期会立即生效；早于出生日期的值无效。 |
| 叛变 | `rebel_leader = { name = "Ivan Paskevich" }` | 将领转入叛军 `REB`。也可简写为 `rebel_leader = RUS_ORLOV` 或使用 `leader_id`。 |
| 投奔外国 | `defect_leader = { id = RUS_SOKOLOV target = FRA }` | 转到 `target` 指定的另一国家；转入 `REB` 请使用 `rebel_leader`。 |

将领转移时会卸任原部队的指挥职务，**部队仍属于原国家**。已关联的历史 ID 和人物经历会保留；之后再调整其肖像或特质时，要在其新归属国的国家作用域中执行。

按姓名查找会忽略首尾空格和制表符，中间的空格及拼写必须与游戏内完整姓名一致。`set_leader_traits`、`set_leader_portrait`、`set_leader_death_date`、`rebel_leader`、`defect_leader` 遇到重名时不执行；`kill_leader_name` 遇到重名时处理名单中的第一位。要区分重名，请使用 `leader_id` 或 `historical_id`。

### 条件查询

| 条件 | 查询范围 |
|---|---|
| `has_leader_named = "Prince Vasilchikov"` | 当前国家名单中能否按完整姓名找到唯一一名将领，适用于原版和随机将领。 |
| `has_historical_leader = RUS_ORLOV` | 当前国家拥有这名在世的历史将领。 |
| `historical_leader_exists = RUS_SOKOLOV` | 全局查询这名历史将领是否仍在世；可在块内用 `country` 限定当前归属。 |
| `historical_leader_has_appeared = RUS_ORLOV` | 这局游戏中是否曾登场，包括已经死亡、叛变或投奔外国的人物；只接受历史 ID。 |

`has_historical_leader` 和 `historical_leader_exists` 也支持块形式，块内条件需要同时满足。`age` 和 `max_age` 是包含边界的年龄下限与上限；还可用 `type`、`personality`、`background` 精确匹配，或用 `rebelled = yes/no`、`defected = yes/no` 检查是否有过加入叛军或投奔他国经历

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

上例要求索科洛夫当前在法国海军服役、曾投奔外国，且年龄在 35 至 60 岁之间。要让任命决议只出现一次，可在 `potential` 中使用 `NOT = { historical_leader_has_appeared = RUS_SOKOLOV }`；将领离开俄国后，仅检查俄国当前是否拥有他会使旧决议重新出现。

### 存档与检查

- 每一个历史 ID 在同一局游戏中只能登场一次，人物死亡后也不能再次任命同一 ID；`historical_leader_has_appeared` 仍为真。
- 原版将领数据由游戏保存。V2Extend 会把历史 ID 和扩展信息写在同一个 `.v2` 文件尾部的 `# athena_leader_v2` 注释中；备份、转移或处理存档时请保留这些注释。
- 修改预设、肖像或特质后重启游戏。排查时在 `V2Extend.log` 中搜索 `historical_leader`；随机特质池可搜索 `leader_pool`。
- 在军事面板把鼠标移到将领头像上可查看年龄、出生日期和指定死亡日期。

## Cosmetic Tag 国家外观

V2Extend 0.16.0 起，可以用一条效果切换国家的国名、形容词、国旗和政治地图颜色。设置后原来的国家 TAG 仍然有效，政体、执政党、外交关系和领土不变。0.16.1 起，应用、切换或清除预设时，地图上的国名大字会立即更新，暂停时也能看到变化；读档后再选择历史剧本，会清除上一局外观并恢复剧本默认值。

### 定义预设

在 Mod 的 `common/cosmetic_tags/` 目录中建立一个 UTF-8 文本文件，例如 `russia.txt`。一个文件可以包含多个预设：

```txt
RUS_SOVIET = {
    name = "苏维埃社会主义共和国联盟"
    adjective = "苏联"
    flag = "RUS_communist.tga"
    color = { 180 20 20 }
}

RUS_DEMO_NAME = {
    name = "俄罗斯联邦"
}
```

| 字段 | 用途 |
|---|---|
| `name` | 国名，直接填写显示文本。含中文或空格时建议加英文双引号。 |
| `adjective` | 国家形容词，供 `$COUNTRY_ADJ$` 等使用原版形容词查询的文本使用。 |
| `flag` | 旗图，默认从 `gfx/flags/` 查找。示例使用原版俄国共产主义旗帜。 |
| `color` | 政治地图颜色，按红、绿、蓝顺序填三个 0 到 255 的整数，黑色可写 `{ 0 0 0 }`。 |

每个预设至少填写一项。**切换时整套替换**：从 `RUS_SOVIET` 切到 `RUS_DEMO_NAME` 后，仅国名显示为“俄罗斯联邦”，旗帜、形容词和颜色立即回到当前国家及政体本来的设置。每个预设可以被多个国家使用，ID 中的 `RUS_` 只是命名习惯。

### 在脚本中使用

| 写法 | 位置 | 作用 |
|---|---|---|
| `set_cosmetic_tag = RUS_SOVIET` | 效果 | 为当前国家应用指定预设 |
| `has_cosmetic_tag = RUS_SOVIET` | 条件 | 仅当前国家正在使用这个 ID 时为真，可放入 `NOT`、`OR` 等条件块 |
| `drop_cosmetic_tag = yes` | 效果 | 移除当前国家的外观，恢复默认显示 |

下面的决议在俄国采用苏联外观后可用，执行后恢复默认。条件里的 `tag = RUS` 依然成立：

```txt
political_decisions = {
    athena_cosmetic_restore = {
        potential = {
            tag = RUS
            ai = no
            has_cosmetic_tag = RUS_SOVIET
        }
        allow = { always = yes }
        effect = { drop_cosmetic_tag = yes }
        ai_will_do = { factor = 0 }
    }
}
```

事件的 `immediate`、`option`，决议和 `on_actions` 的效果块都可以使用国家作用域，例如 `RUS = { set_cosmetic_tag = RUS_SOVIET }`。不要将效果直接写在 `history/countries` 中。效果和条件均提供中文说明。

### 资源、字体与错误处理

- ID 区分大小写，长度为 1 到 96 个字符，可用英文字母、数字、下划线、连字符和点。字段名不区分大小写。空预设、重复字段、未知字段、空白文本和无效 RGB 都会使该条定义失效。
- 预设从游戏和当前 Mod 的 `common/cosmetic_tags/*.txt` 读取。同一目录按文件名排序，后读到的有效定义覆盖同名预设；Mod 优先于游戏目录。修改文件后重启游戏。
- `flag` 支持 `RUS_communist`、`special/new.png` 和 `gfx/flags/new.tga` 等相对路径。省略扩展名时补 `.tga`，支持 TGA、PNG、DDS 和 BMP。禁止绝对路径、盘符和 `..`。同名图片优先从 Mod 查找。
- 外观国旗优先于 `government_flag`。清除外观或换用不指定旗图的预设后，会按当前政体重新选择旗帜。颜色覆盖也会随预设撤销。少数直接使用固定本地化键的界面可能仍显示原文本。
- 在已核验的 3.04 汉化版地图字体上，如果预设的 `name` 或 `adjective` 用到原字体缺失的汉字，加载时会用系统楷体补入所需的地图字形，并记录 `cosmetic_tag: supplemented ...`。这一处理只在内存中修改字体数据，不改写磁盘文件；字体文件已被替换或不是已核验版本时不做补充。
- 未定义的 ID、非法路径、缺少图片或图片解码失败时，设置不生效，之前的外观保持不变。排查时在 `V2Extend.log` 中搜索 `cosmetic_tag` 或 `save_persistence`。

### 旧脚本与存档

**0.16.0 已移除 `change_country_name` 和 `change_tag_flag` 两个脚本关键字。** 把原来的国名和旗图填入同一预设的 `name`、`flag` 字段，在事件或决议中改用 `set_cosmetic_tag`。原先用空字符串恢复默认的脚本改用 `drop_cosmetic_tag = yes`。只需修改一项时定义单字段预设即可。

存档在 `athena_v2extend_country_customization` 块的 `cosmetic_tags` 段中记录真实国家 TAG 与预设 ID 的对应关系。读档时按当前 Mod 定义恢复；若预设已被删除、改名或资源无效，该国回到默认外观，日志记录原因。移除全部外观后重新存档会清掉这个块。

0.15.0 的旧档仍会恢复原有的国名和旗图。由于旧档没有预设 ID，`has_cosmetic_tag` 对这些旧外观返回假；重新存档仍会保留旧值，直到使用新预设或清除外观。读取没有外观数据的存档，或在读档后切回历史剧本，都会清除上一局的自定义国名、形容词、国旗和地图颜色。

完整示例见 [Cosmetic Tag 演示 Mod](cosmetic-tags-demo/README.md)，包含俄国的两套预设和三个决议。

## 动态地名

在 EU4 中，不同文化的国家占领不同省份时，会根据国家的主流文化对地名进行动态变更。V2Extend 0.13.0 起也可以在《维多利亚 2》中使用：新建一个本地化 CSV，按“文化键_省份 ID”或“文化键_地区键”的格式填写，特定主体文化的国家拥有该省/州时就会显示对应名称。

原生 `change_province_name` 在动态键有效时会被动态名覆盖，回退时恢复原生名。省看省 owner，州看 state owner；只认 **primary culture**，accepted 不触发，controller/占领不改名。REB、无主、`noculture`、缺键、空值、`*`、空白会回退原版。

### 键格式与编写规则

- **省份键**：`<文化内部键>_<数字省份ID>`，例如 `czech_625`、`south_german_619`。
- **地区/州键**：`<文化内部键>_<regionKey>`，例如 `czech_AUS_625`、`wallonian_BEL_394`、`north_german_BEL_394`。这里的 `AUS_625`、`BEL_394` 是 `map/region.txt` 中的地区键，不是数字地区索引；地区键的后缀不一定等于首省 ID。
- **文化键**必须是 `common/cultures.txt` 里的内部键，例如 `south_german`、`north_german`、`wallonian`、`czech`、`polish`；不是本地化显示名（如“捷克”），也不是文化组名（如 `germanic`）。键区分大小写。
- 在 Mod 的 `localisation/` 目录下新建一个会被游戏加载的 `*.csv`（建议用独立文件名，如 `zz_dynamic_names.csv`），按原版 CSV 的 GBK/CP936 编码和分号列格式写入。**每个 CSV 的第一行会被游戏加载器忽略**，所以第一行请写成表头/注释，真实键从第二行开始：

```csv
#dynamic_names;English;French;German;;Spanish;;;;;;;;x
czech_625;【捷克】布拉格;;;;;;;;;;;;x
czech_AUS_625;【捷克】波希米亚;;;;;;;;;;;;x
wallonian_BEL_394;【瓦隆】瓦隆;;;;;;;;;;;;x
north_german_BEL_394;【北德】瓦隆;;;;;;;;;;;;x
```

如果直接把 `czech_625` 写在文件第一行，这个键会静默失效。空值、只有空白或 `*` 视为没有动态名。避免重复键；重复时按游戏本地化表自身的覆盖规则处理。

### 显示与刷新

- 动态键存在时，**整段替换**该省/地区名。分裂地区（如 `BEL_394` 同时有 BEL、LUX 的省份，`AUS_702` 有 AUS、KRA 的省份）按各 `CState` 的实际 owner 主体文化分别取名，**不再保留**原版“国名 + 空格”前缀。键缺失或空值时回退原版，此时保留原版前缀。`$REGIONNAME$` 等没有独立 state owner 的路径以地区首省所属州的主体文化近似。
- 地图省名标签在进入地图约 1.5 秒后开始检查，每 500 毫秒更新一次有变化的标签，并保留标签原有的坐标、角度和缩放。缩放、平移或重建标签后也会重新应用动态名。放大到省级视图才能看见省名；部队标记和相邻标签可能遮住文字。
- 自 V2Extend 0.13.1 起不再把动态名写入省份模板。没有动态键、值为空或主体文化不匹配时显示原生省名/模板名；玩家或脚本通过 `change_province_name`、`change_region_name` 设置的名字在动态键失效后会重新显示。
- 当前只覆盖 `$PROVINCENAME$`、`$STATE$`/`$STATENAME$`、`$REGIONNAME$`、省/州面板和地图省名等名称显示。极少数只走 region-only getter 的州 tooltip 可能按地区首省所属州的主体文化显示，而不是 state owner。
- 本汉化版原地图字体缺少 `【】`；动态省名中的这对符号在地图上会显示为 `[]`，其他面板和事件仍按 CSV 原文显示。Cosmetic Tag 的缺字补充只针对国名/形容词用到的汉字，不会改变这一限制。

排查时在 `V2Extend.log` 中搜索 `dynamic_names`。若名字没有变化，依次检查动态键是否从 CSV 第 2 行开始、文化键是否为内部键、owner 是否正确（不是 controller）、是否误用了 accepted culture、值是否为空或 `*`、键是否大小写不符。

## 超事件

在一些《钢铁雄心 4》Mod 中，高技术力的 Modder 可以制作出超事件。现在在《维多利亚 2》中也可以实现：在事件最外层加上 `Superevent = yes`，即可使用扩展的事件窗口。

![超事件界面示例](docs/images/readme/image-20261222210201793.png)

还可以指定样式、图片、音频和视频：

```txt
country_event = {
    id = 998873
    title = "V2E_NAME3"
    desc = "V2E_DESC3"
    is_triggered_only = yes
    Superevent = yes
    SuperEventStyle = "Aurora"
    SuperEventVoice = "media/bells.mp3"
    SuperEventVideo = "media/sky.mp4"
    SuperEventpicture = "gfx/pictures/events/airship.tga"
    option = { name = "V2E_OPT3" }
}
```

- `SuperEventVideo` 也兼容 `SuperEventVidoe` 拼法。视频只取画面，使用 H.264 MP4 等游戏可播放的格式；配音使用单独的 MP3。资源路径从事件所属 Mod 的目录开始查找，再查游戏根目录。
- 同时指定图片和视频时，先显示图片；视频解码成功后显示视频。图片超事件可使用 `SuperEventpicture`。
- 点击选项按钮或按主键盘数字 1 到 9 选择，长正文可用滚轮翻阅；超过 12 个选项时使用游戏原生窗口，按 Esc 可切回原版事件框。
- 需要兼容未安装 V2Extend 的环境时，可把每个扩展字段单独放在一行并写成 `# SuperEvent...` 注释；V2Extend 会识别并启用，原版会当作注释忽略。其他原版字段保持正常写法。

![超事件效果示例](docs/images/readme/image-20261222211312091.png)

## 超事件样式自定义

在 Mod 的 `interface/v2super.ini` 中定义样式。所有超事件继承 `[SuperEvent]` 默认值，命名样式（例如 `[Style.Aurora]`）只需要写与默认值不同的项。可以在 `[SuperEvent]` 中设置 `Width`、`Font`、`Accent` 等默认值，在 `[Style.War]` 中设置 `TitleColor`、`PanelColor`、`ButtonColumns` 等。完整的参数表、取值范围和贴图写法见 [界面样式说明](dist/UI.md)。

```ini
[SuperEvent]
Width=800
Font=Microsoft YaHei
FontSize=22
Accent=C7AD77

[Style.War]
TitleColor=FFD9AA
PanelColor=1D1110
ButtonColumns=2
```

- 在事件最外层写 `SuperEventStyle = "War"` 即可匹配 `[Style.War]`；省略样式名或拼错名称时使用 `[SuperEvent]`。省略 INI 时使用 DLL 内置样式。
- 先找实际加载的事件文件所属 Mod 的 `interface/v2super.ini`，找不到才读游戏根目录的 `interface/v2super.ini`；两份 INI 不合并。
- 超事件显示期间修改 INI 后按 **F5** 可重排窗口并重读贴图，音视频保持原有进度；修改事件脚本或本地化 CSV 后需重启游戏。
- 标题、正文和按钮文字可用 `§EC(R,G,B)` 自定义 RGB 颜色，详见[自定义文本颜色](#自定义文本颜色)。

## 按名称杀死将领

原版保留了一条来自《钢铁雄心 3》的废用效果 `kill_leader`，它需要填写将领的内部数字编号。在《维多利亚 2》中，将领 ID 只能在每局存档中查找，而且随机招募的将领编号并不固定。V2Extend 0.5 起提供 `kill_leader_name`，可按完整姓名查找并移除当前国家的将领：

```txt
option = {
    name = "EVTOPTA12345"
    Kill_leader_name = "Full Leader Name"
}
```

- 只在该效果所在国家作用域的将领名单中查找。姓名匹配忽略首尾空格和制表符，但姓名中间的空格、拼写及大小写需与游戏记录一致。
- 同名将领有多个时，处理名单里的第一个；再次触发可处理下一个。找不到对应将领时不做任何事，并在 `V2Extend.log` 记录 `kill_leader_name: skipped ...`。
- 可以写在事件的 `immediate`、`option`、`random_list` 等效果块，也可以写在 `decisions` 决议的效果块；`common/on_actions.txt` 中的效果块也会被处理。
- 需要兼容未安装 V2Extend 的玩家时，可把整行写成 `# Kill_leader_name = "..."`。原版会当作注释，V2Extend 则会在内存中启用它，不会改写磁盘上的脚本。

## 火星兵 sub_unit

原版 `sub_unit` 允许在省份生成一支指定类型的陆军单位，但生成结果通常有 100,000 人、补给为 0 且无法移动的问题。V2Extend 修复了新建陆军单位的兵力统计和移动相关属性，并新增 `unit_value` 用于指定人数：

```txt
sub_unit = {
    type = infantry
    value = current
    unit_value = 1500
}
```

- 上例会在上级作用域对应的省份得到一支 1500 人的步兵。`type` 填兵种键，`value` 填目标省份；`value = current` 表示当前省份，在 `capital_scope` 等作用域里可按原版语义使用。
- 省略 `unit_value` 时默认创建 1000 人。人数可设为 1–100000；大于 100000 按 100000 处理，非法值或非正数按默认 1000 处理。超过该兵种最大兵力时，创建时会按指定值保留，之后在合并、读档等重算时可能被夹回兵种上限。
- 修复后新生成的陆军单位会刷新移动速度、组织度等统计，可以正常移动；面板与事件效果的生成提示也会显示实际人数（如“获得1500人的步兵”）。
- 支持事件和决议。兼容未安装 V2Extend 的环境时，可把 `unit_value` 单独写成注释行 `# unit_value = 2000`；原版会忽略它，V2Extend 会识别。
- 此修复只作用于新生成的陆军单位；旧版 0.7.0 已经生成且速度仍为 0 的单位，需要重新生成或与其它单位合并触发游戏自身的属性重算。

## 自定义效果提示

`custom_effect_tooltip` 和 `hidden_effect` 是 HOI4 风格的提示控制效果，V2Extend 0.8.0 起提供：

```txt
custom_effect_tooltip = "V2E_TOPT1"
```

![自定义效果提示示例](docs/images/readme/image-20261222213712212.png)

```txt
hidden_effect = {
    capital_scope = {
        sub_unit = {
            type = infantry
            value = current
            unit_value = 1234
        }
    }
}
```

- `custom_effect_tooltip = <本地化键>`：显示该键对应的本地化文本，本身不改变游戏状态。文本可包含颜色标记和换行；值也可以不加引号。它出现在事件 `immediate` 正文、事件选项提示和决议效果提示中，顺序与脚本一致。
- `hidden_effect = { ... }`：执行块内所有子效果，但不在效果提示中显示。适合隐藏生成部队等中间步骤，只留下 `custom_effect_tooltip` 或其它可见效果。嵌套在其中的 `custom_effect_tooltip` 也会被隐藏。
- `hidden_effect = {` 的等号与左花括号之间必须保留空格或制表符，不要把 `{` 换到下一行，也不要在关键字与 `{` 之间写注释。不符合这一格式时，扩展会跳过该项。
- 两个关键字可用于事件 `immediate`、事件 `option` 的效果、决议 `effect` 和 `common/on_actions.txt` 的效果块。`on_actions` 通常没有可见提示，但子效果照常执行。
- `custom_effect_tooltip` 的值是本地化键，不是字面文本；键缺失时界面会直接显示键名，并在 `V2Extend.log` 记录 `custom_effect_tooltip: missing localisation ...`。

## 自定义文本颜色

原版支持 `§Y`、`§G`、`§R`、`§W` 等预设颜色，以 `§!` 结束。V2Extend 还支持以 RGB 数值自定义事件和本地化文本的颜色。在按 GBK 编码的 CSV 文本中写：

```txt
§EC(230,65,40)赤红§!
```

三个数字分别是红、绿、蓝分量，范围为 0 至 255；识别原版单字节颜色前缀和 GBK 编码下的节号。下图是游戏中的显示效果：

![自定义 RGB 文本颜色示例](docs/images/readme/image-20261222214306076.png)

![自定义 RGB 文本颜色在正文中的示例](docs/images/readme/image-20261222214326037.png)

本地化 CSV 请继续以 GBK/CP936 编码保存，不要用 UTF-8 覆盖原版文件。RGB 参数中的逗号在纯文本编辑器中输入即可，表格软件可能会自动改动分列或加引号。

## 按钮声音自定义

在事件选项块中添加 `EventOptionVoice`，即可指定该选项被按下后播放的声音：

```txt
option = {
    name = "V2E_OPT3"
    EventOptionVoice = "media/chime.mp3"
}
```

路径从事件所属 Mod 的目录开始查找，再查游戏根目录。它也可以独立用在普通事件中；`SuperEventVoice` 则用于给超事件窗口配旁白或音效。

## 自定义国家政体旗帜

原版通过 `governments.txt` 中的 `flagType` 为同一类政体指定国家旗帜后缀，但新增一个全局 `flagType` 往往要为所有国家准备同名旗图。V2Extend 0.9.0 起，`government_flag` 可以让指定国家在指定政体下使用单独旗图，不必新建全局 `flagType`。

在 Mod 的 `common/countries/` 中编辑对应国家属性文件，把规则放在最外层，和 `color`、`graphical_culture` 同级。国家代码取自游戏实际读取的 `common/countries.txt`，例如 `RUS` 对应 `countries/Russia.txt`：

```txt
government_flag = {
    government_type = absolute_monarchy
    flag_file = "gfx/flags/RUS_imperial.tga"
}
government_flag = {
    government_type = hms_government
    flag_file = "RUS_constitutional.tga"
}
```

- `government_type` 填 `common/governments.txt` 中最外层的政体键；即使两个政体共用同一个 `flagType`，也能分别指定。
- `flag_file` 可以写文件名、相对于 `gfx/flags/` 的子路径，或以 `gfx/` 开头的路径。省略扩展名时自动补 `.tga`。路径含空格时使用英文双引号。优先从该国属性文件所在的 Mod 根目录查找，再查游戏根目录；禁止绝对路径和 `..`。
- 建议沿用本版原旗帜的 93 × 64 像素 TGA；也接受 D3DX9 可解码的 PNG、BMP 和普通二维 DDS。图片会按格缩放并绘制到国旗位置。
- 自定义规则优先于原版 `govt_flag` 的其它历史特例。Cosmetic Tag 的 `flag` 又优先于本规则；清除外观后重新按当前政体和本规则选旗。
- 同一国家、同一政体有多条完整定义时取最后一条。没有规则、政体不存在、图片缺失或无法读取时保留原版行为，包括 `governments.txt` 的 `flagType` 以及 `history` 中的 `govt_flag` 特例。
- 此功能只解决特定国家、特定政体的外观差异，不替代原版全局 `flagType` 的文件契约；你仍需要准备原版已有的对应后缀国旗和基础国旗。
- 保存后重启游戏。排查时在 `V2Extend.log` 中搜索 `government_flag:`。

## 指定执政党

原版 `ruling_party_ideology` 只能按意识形态选择执政党；当一个国家同时有多个同意识形态政党时，会选政党列表中最早的党。V2Extend 0.10.0 起提供 `ruling_party_name`，可以直接按政党内部名称键精确指定或判断当前执政党。

### 作为效果：指定执政党

```txt
country_event = {
    id = 990100
    ...
    immediate = {
        # 让奥地利由 AUS_conservative 改由 AUS_conservative_2 执政
        AUS = {
            ruling_party_name = AUS_conservative_2
        }
    }
    option = { name = "MY_OPTION" }
}
```

- 值为该国 `common/countries/*.txt` 中政党条目的原始键（例如 `AUS_conservative_2`），不是本地化显示名。名称键区分大小写，按原始字节精确匹配。
- 效果作用于当前国家作用域，可用 `AUS = { ... }` 指定其它国家。只在该国当前有效的政党列表中查找；找不到、尚未生效或已经过期时不做改动，并记录 `ruling_party_name: party '...' not found`。
- 与原版 `ruling_party_ideology` 一样，只切换执政党并刷新相关派生状态，不修改政党支持率、上议院或选举结果。切换结果会随正常存档保存。
- 效果说明沿用原版模板，在事件或决议提示中显示该国新执政党的名称。

### 作为条件：判断当前执政党

```txt
country_event = {
    ...
    trigger = {
        AUS = {
            ruling_party_name = AUS_conservative_2
        }
    }
    ...
}
```

- 当前执政党的内部名称键与给定值完全一致时返回真，否则返回假，语义与 `ruling_party = <键>` 相同。
- 可用于事件 `trigger`、决议 `potential` / `allow`、效果作用域中的 `limit`，以及 `AND` / `OR` / `NOT` 等通用条件块。条件提示沿用原版“是/不是执政党”的文本，并显示脚本中的原始键。
- 不支持作为 `history/countries` 中的历史字段；历史文件请继续使用原版 `ruling_party = <键>`。兼容未安装 V2Extend 的环境时，不能靠 `#` 注释启用这个关键字，请把使用它的事件或决议放进可选内容。

## 在指定地区兴建工厂

原版 `build_factory_in_capital_state` 只能在首都所在州建厂，`build_fort_in_capital` 和 `build_railway_in_capital` 也只能作用于首都所在省。V2Extend 0.11.0 新增 `build_factory_in_state`，0.12.0 起同时支持工厂、要塞、海军基地和铁路，可在脚本中指定目标州或目标省。

```txt
country_event = {
    id = 990100
    ...
    immediate = {
        # 在奥地利波希米亚州（AUS_625）开始兴建一座玻璃厂
        AUS = {
            build_factory_in_state = {
                factory_type = glass_factory
                state = AUS_625
            }
        }
    }
    option = { name = "MY_OPTION" }
}
```

`state` 也可以写数字省份 ID，例如 `state = 625`。数字表示**省份 ID，不是州键的后缀**：`state = AUS_613` 选的是 `AUS_613` 州，而 `state = 613` 选的是 613 号省所属的州。

### 建筑类型与 `state`

- `factory_type` 填 `common/buildings.txt` 中的建筑键：
  - **工厂**（`type = factory`）：`fabric_factory`、`cement_factory`、`glass_factory`、`steel_factory`、`lumber_mill`、`canned_food_factory`、`small_arms_factory`、`clipper_shipyard` 等，共 30 个。
  - **省建筑**：`fort`、`naval_base`、`railroad`。未知建筑键不执行，并记录 `unknown building` 日志。
- **州区域键**使用 `map/region.txt` 中的键，例如 `AUS_619`（维也纳）、`AUS_625`（波希米亚）、`BEL_387`（佛兰德）。分裂归属的州会按当前国家作用域选择属于该国的部分（例如 `BEL_394` 在 `BEL = { ... }` 下对应比利时部分，在 `LUX = { ... }` 下对应卢森堡部分）。
- **目标是工厂**时，数字省份只用于定位所属州，工厂建在整个州。
- **目标是省建筑**时，数字省份表示精确目标省（如 `state = 620` 就在 620 号省建/升级）。写州区域键时，`fort` / `railroad` 默认作用于该州首府省（若首府非本国所有，则退回州内首个本国省）；`naval_base` 优先尝试首府省，若首府无港或不可建，再选州内首个“属于当前国家、有港口且可建”的省，不会默认给全州各省建造。

目标州/省必须存在并属于当前国家作用域；他国州省、无主州省、未知键或越界省份不执行并记录日志。要在他国建造，请使用国家作用域，例如 `BEL = { build_factory_in_state = { ... state = BEL_387 } }`。

### 工厂与省建筑的区别

- **工厂**沿用 0.11.0 的施工语义：与 `build_factory_in_capital_state` 一样，目标州会立刻增加一个等级 0 的在建工厂，按正常工期完工，走游戏资金和成本计算。重复调用会追加新的在建工厂，不会合并升级。
- 工厂仍受原版科技门槛限制：文明国家需要已解锁对应科技，未文明国家跳过科技门槛。它不检查“已有同型工厂”、州内 8 个建筑上限或殖民州等条件，需要时请在脚本中自行判断。
- **省建筑** `fort` / `naval_base` / `railroad` 采用原版省建筑效果的路径：调用成功后立即把目标省对应建筑提高 1 级，**不扣资金、不进入施工队列、没有工期**。等级上限为建筑自身的 `max_level`，并受科技等级上限约束。
- 省建筑沿用原版资格检查：目标省属于当前国家，文明国家需解锁对应科技；`naval_base` 需要港口，且同州其它省的已有或在建海军基地会阻止新建；`railroad` 的 `pop_build_factory` 文明限制在本效果中跳过。1836 年奥地利和比利时开局的科技等级上限均为 1，因此已解锁且满足资格的建筑首次升到 1 级可成功，继续升级需先研究对应科技；奥地利 1836 年尚未解锁铁路。
- 可用于事件 `immediate`、事件 `option` 的效果、决议 `effect` 和效果作用域（含 `hidden_effect`、`random_list` 等）。不要写进 `history/countries`；历史文件请继续使用原版效果。兼容未安装 V2Extend 的环境时，请把事件或决议做成可选内容。
- 效果说明会显示解析后的州名和建筑名。排查时在 `V2Extend.log` 中搜索 `build_factory_in_state:`，可看到成功、未解锁、未拥有、科技等级上限或目标省不满足条件等原因。

## 构建与开发

- 使用 Visual Studio 的 C++ x86 构建工具（含 `vcvars32`），在仓库根目录运行 `build.cmd`。脚本会编译加载器、示例插件、V2Extend 和启动器，产物输出到 `dist/`，并运行 `tests/test.cpp` 的单元测试。
- `tests/test.cpp` 覆盖动态地图标签、Cosmetic Tag 定义与存档、历史将领与专属特质、国家政体旗帜、文本标记、脚本重写、加载器配置及超事件界面；另行运行 `tests/flags.cmd` 可执行 `tests/flags.cpp` 的国旗图层布局、D3D9 像素、Cosmetic Tag 切换与回退测试（需要 `build/qa` 下的测试资源）。
- 主要源码：`src/historical_leaders.h`、`src/leader_*.cpp/h` 负责历史人物、原生将领、肖像、特质池、运行时效果与存档；`src/cosmetic_tags.h` 解析预设与存档，`src/country_customization.cpp` 处理外观效果、条件、说明和游戏内显示；`src/map_font.cpp` 补充 Cosmetic Tag 所需地图字形；`src/government_flags.cpp` 负责国旗图层与动态覆盖；`src/dynamic_names.cpp` 负责动态地名；`src/build_factory_state.cpp` 负责指定地区建厂；`src/ruling_party.cpp` 负责执政党与效果工厂分发。
- `dist/Athena/plugins/V2Extend.dll` 是插件本体；`Athena-1.0.zip` 是包含加载器与 V2Extend 的发布包。`Athena-CosmeticTags-Demo.zip` 和 `Athena-HistoricalLeaders-Demo.zip` 是同批新增的独立演示包。

## 版本记录

- **V2Extend 0.17.1** 新增 `common/leader_traits/*.txt` 追加式特质定义，随[灰大衣归来 · 拿破仑 1836](napoleon-mod/README.md)提供示例。
- **V2Extend 0.17.0**（2026-12-24）：新增历史将领与专属特质、指定肖像/生日或年龄/死亡日期/初始威望、叛变与投奔、将领条件查询及历史记录存档；扩展特质随机池排除规则；将领姓名查找忽略首尾空白。
- **V2Extend 0.16.1**（2026-12-24）：修复切换或清除 Cosmetic Tag 后地图国名未刷新的问题；读档后再选择历史剧本会清理外观并恢复剧本默认值；为已核验的地图字体补充 Cosmetic Tag 缺失的汉字字形。
- **V2Extend 0.16.0**（2026-12-24）：新增 `set_cosmetic_tag`、`has_cosmetic_tag`、`drop_cosmetic_tag`；支持形容词、国旗与政治地图颜色；**移除** `change_country_name`、`change_tag_flag`；支持恢复 [0.15.0](README-0.15.0.md) 存档中的旧国名与国旗。
- **V2Extend 0.15.0**（2026-12-24）：`change_country_name` / `change_tag_flag` 的覆盖随 `.v2` 存档保存，按真实国家 TAG 在读档/重启后恢复；没有覆盖时保持原版行为，并兼容旧存档。
- **V2Extend 0.14.0**（2026-12-24）：新增 `change_country_name`、`change_tag_flag` 及事件窗口中的可见说明文字。
- **V2Extend 0.13.1**（2026-12-23）：动态省名/地区名的地图标签刷新，保留标签坐标、角度和缩放；不再写入省份模板。
- **V2Extend 0.13.0**：按归属者主体文化自动切换动态省名、地区名，直接读取本地化表。
- **V2Extend 0.12.0**：`build_factory_in_state` 支持 `fort` / `naval_base` / `railroad`。
- **V2Extend 0.11.0**：新增 `build_factory_in_state`，可在指定州兴建工厂。
- **V2Extend 0.10.0**：新增 `ruling_party_name` 执政党效果与条件。
- **V2Extend 0.9.0**：新增按国家、政体定制国旗的 `government_flag`。
- **V2Extend 0.8.0**：新增 `custom_effect_tooltip` 与 `hidden_effect`。
