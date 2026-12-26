# Athena：维多利亚 2 的 Mod 扩展平台

雅典娜（Athena）是为《维多利亚 2》Modder 开发的扩展平台，由鸽王尤里零借助 AI 开发。它通过 Athena 加载器在运行时加载原生插件，为游戏补充事件表现、文本、国家外观、将领和脚本效果等 Mod 接口，不需要改写 `v2game.exe` 或磁盘上的 Mod 脚本。

> **当前版本：V2Extend 0.22.0（2026-12-26）**
>
> **[下载 Athena 主包](https://github.com/Yuri-Zero/Athena/releases/download/v0.22.0/Athena-1.0.zip)** · [v0.22.0 更新记录和附件](https://github.com/Yuri-Zero/Athena/releases/tag/v0.22.0) · [SHA-256 校验值](https://github.com/Yuri-Zero/Athena/releases/download/v0.22.0/SHA256SUMS.txt)
>
> 本版支持 [Scripted GUI 的 AI 按钮策略](#ai-按钮策略)。Modder 可指定允许 AI 执行的按钮、使用条件、相对权重和冷却天数。旧界面默认保持原有行为。
>
> V2Extend 0.21.0 增加[条件分支、事件目标和变量运算](#条件分支事件目标和变量运算)。事件和决议可以把国家、省份或 POP 保存为目标，计算数值，并将结果传给[军团与人口指令](#军团生成军队效忠与人口指令)。
>
> [Scripted GUI](#scripted-gui-国家专属界面) 可通过 `gui:` 与事件脚本共享当前国家的界面变量。
>
> **升级提醒：** V2Extend 0.16.0 已移除 `change_country_name` 和 `change_tag_flag` 两个旧脚本关键字，旧脚本请迁移到 Cosmetic Tag。0.15.0 的[旧存档](README-0.15.0.md)仍可读取并恢复其中的自定义国名与国旗。

## 目录

- [安装与启动](#安装与启动)
- [更新速览](#更新速览)
- [条件分支、事件目标和变量运算](#条件分支事件目标和变量运算)
  - [`if` / `else_if` / `else`](#条件分支) · [`event_target` 事件目标](#事件目标) · [变量作用域](#变量作用域)
  - [变量赋值与比较](#变量赋值与比较) · [变量运算指令](#变量运算指令) · [表达式与动态参数](#表达式与动态参数)
- [军团生成、军队效忠与人口指令](#军团生成军队效忠与人口指令)
  - [`create_army`](#create_army-组建军团) · [`set_leader_loyalty`](#set_leader_loyalty-设置效忠) · [`transfer_army`](#transfer_army-移交军团) · [POP 迁移与转化](#pop-迁移与转化)
- [Scripted GUI 国家专属界面](#scripted-gui-国家专属界面)
  - [窗口与按钮](#窗口与按钮的绑定规则) · [界面变量与事件变量](#界面变量与事件变量互通)
  - [AI 按钮策略](#ai-按钮策略) · [动态权重与列表行](#动态权重与列表行) · [AI 条件排查](#ai-条件排查)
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
- 当前插件版本以 `V2Extend.log` 中的 `V2Extend 0.22.0 / 3.04 CN active` 为准。

### 安装

下载 [Athena-1.0.zip](https://github.com/Yuri-Zero/Athena/releases/download/v0.22.0/Athena-1.0.zip)。文件名中的 1.0 是加载器版本，包内插件为 V2Extend 0.22.0。GitHub 自动生成的 Source code 压缩包只含源码和资源，编译好的 DLL 在发布附件中。

完全退出游戏，按以下目录结构将文件解压到 `v2game.exe` 所在目录。已安装 Athena 1.0 的用户可以先备份原插件，再单独替换 `Athena/plugins/V2Extend.dll`，保留原有的 `Athena.ini` 和 Mod。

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

[本版发布页](https://github.com/Yuri-Zero/Athena/releases/tag/v0.22.0)提供前五项示例。标注“仅 Mod”的附件需要先安装主包。每个示例的启动方式和存档位置见对应说明。

| 示例 | 内容 | 位置 |
|---|---|---|
| AI 按钮策略 | 同一组按钮由玩家手动选择，AI 按条件和权重选择 | [语法与文件](gui-ai-demo/README.md) · [仅 Mod](https://github.com/Yuri-Zero/Athena/releases/download/v0.22.0/Athena-GUI-AI-Demo.zip) |
| 维也纳的机床订单 | 奥地利签约、存档后结算，向普鲁士付款并培训工人 | [演示说明](flow-demo/README.md) · [仅 Mod](https://github.com/Yuri-Zero/Athena/releases/download/v0.22.0/Athena-Flow-Demo.zip) |
| 军团、内战与人口 | 组建志愿军团、俄军倒戈、奥地利人口转职与迁移 | [演示说明](campaign-demo/README.md) · [仅 Mod](https://github.com/Yuri-Zero/Athena/releases/download/v0.22.0/Athena-Campaign-Demo.zip) |
| Scripted GUI 法俄示例 | 法国编排演习、俄国勘测路线，按 F7 打开国家专属界面 | [演示说明](scripted-gui-demo/README.md) · [完整包](https://github.com/Yuri-Zero/Athena/releases/download/v0.22.0/Athena-Scripted-GUI-Demo.zip) |
| 末班电报 · 俄罗斯内战 | 在回合制军图上选择阵营、调配补给和移交省份 | [战役说明](russian-civil-war-demo/README.md) · [完整包](https://github.com/Yuri-Zero/Athena/releases/download/v0.22.0/Athena-Russian-Civil-War-Demo.zip) · [仅 Mod](https://github.com/Yuri-Zero/Athena/releases/download/v0.22.0/Athena-Russian-Civil-War-Demo-ModOnly.zip) |
| V2Extend Demo | 超事件、视频、配音与界面样式 | [`dist/mod/V2ExtendDemo`](dist/mod/V2ExtendDemo/) |
| Cosmetic Tag 演示 | 俄国的两套外观预设与三个决议 | [演示说明](cosmetic-tags-demo/README.md) |
| 灰大衣归来 · 拿破仑 1836 | 法国召回拿破仑，附两项独有特质、原创肖像和回归事件 | [Mod 说明](napoleon-mod/README.md) |
| 历史将领演示 | 两位虚构军官、原版将领调任及专属特质 | [演示说明](historical-leaders-demo/README.md) |
| 动态地名演示 | 动态省名/州名与测试事件 | [`dynamic-names-demo`](dynamic-names-demo/) |

## 更新速览

下表列出 V2Extend 从 0.15.0 到 0.22.0 的主要变化。

| 版本 | 主要变化 |
|---|---|
| **0.22.0** | [AI 按钮策略](#ai-按钮策略)允许 AI 按条件和权重执行本国按钮及动态列表行的效果，按国家保存冷却进度。 |
| **0.21.0** | [条件分支和计算](docs/FLOW.md)支持嵌套 `if / else_if / else`、国家、省份和 POP 目标、变量存档，以及向国库、军团和人口指令传入计算结果。 |
| **0.20.0** | [军团和人口](docs/CAMPAIGN.md)支持创建整支军团，按将领效忠或比例转移军队，按指定人数迁移、转职、改变文化或宗教。 |
| **0.19.0** | [Scripted GUI](docs/SCRIPTED_GUI.md) 支持按国家显示窗口、按钮条件和效果、动态列表、决议页挂载及变量存档。 |
| **0.17.1** | 新增 `common/leader_traits/*.txt`，可在独立文件中添加带战斗修正的性格和背景。详见[拿破仑 Mod](napoleon-mod/README.md)。 |
| **0.17.0** | 新增历史将领与专属特质：可指定肖像、生日或年龄、死亡日期与初始威望，支持历史 ID、按名称/编号调整、叛变、投奔外国、条件查询与存档恢复；随机将领可排除专属特质。详见[历史将领与专属特质](#历史将领与专属特质)。 |
| **0.16.1** | 修复应用、切换或清除外观后地图国名大字未立即刷新的问题；读档后再选历史剧本会恢复剧本默认外观；为 Cosmetic Tag 使用的已知地图字体补充缺失汉字字形。 |
| **0.16.0** | 新增 `set_cosmetic_tag`、`has_cosmetic_tag`、`drop_cosmetic_tag`，统一管理国名、形容词、国旗和地图颜色；**移除** `change_country_name`、`change_tag_flag`；兼容恢复 0.15.0 存档中的旧国名和国旗。 |
| **0.15.0** | 国名/国旗覆盖随 `.v2` 存档保存，读档或重启后按国家 TAG 恢复。专项说明见 [README-0.15.0.md](README-0.15.0.md)。 |

0.15.0 的 `change_country_name` / `change_tag_flag` 写法已由 0.16.0 起移除。迁移时把原来的文本和旗图放进同一预设的 `name`、`flag` 字段，在事件或决议中改用 `set_cosmetic_tag`；原来用 `""` 恢复默认的写法改用 `drop_cosmetic_tag = yes`。具体见 [Cosmetic Tag：旧脚本与存档](#旧脚本与存档)。

## 条件分支、事件目标和变量运算

V2Extend 0.21.0 起可在 `events/*.txt`、`decisions/*.txt` 和 `common/on_actions.txt` 中使用以下语法。各文件仍遵循原版的脚本结构。下文的 `...` 表示省略的脚本内容，编写时请换成实际条件或效果。

| 指令类别 | 书写位置 | 返回或执行内容 |
|---|---|---|
| 条件 | 事件的 `trigger`、决议的 `potential` 和 `allow`、分支的 `limit` | 判断是否成立，如 `has_variable = x` |
| 效果 | 事件的 `immediate` 和 `option`、决议的 `effect` 等效果块 | 按书写顺序执行，如 `set_variable = { x = 1 }` |
| 目标作用域 | 条件块或效果块 | 在指定对象上判断条件或执行效果，结束后返回外层作用域 |

变量名和事件目标名区分大小写，长度为 1 至 80 个字符，首字符用英文字母或下划线，其余字符还可用数字。

### 条件分支

**效果**　`if` 开始一组分支，后面可连续接任意个 `else_if` 和最多一个 `else`。

```txt
if = {
    limit = { check_variable = { x >= 80 } }
    set_variable = { level = 2 }
}
else_if = {
    limit = { check_variable = { x >= 50 } }
    set_variable = { level = 1 }
}
else = {
    set_variable = { level = 0 }
}
```

- `if` 和 `else_if` 的第一项必须是非空的 `limit = { 条件 }`，后面直接写效果。`elseif` 是 `else_if` 的别名。`else` 只写效果。
- `limit` 中同级条件默认要求全部成立，可混用原版条件、`AND`、`OR`、`NOT` 和扩展条件。
- 从上往下判断，只执行第一个条件成立的分支。全部不成立时执行 `else`，省略 `else` 则继续下一条指令。效果块内可嵌套另一组分支。两个独立的 `if` 会分别判断。

### 事件目标

**支持对象**　国家、省份、POP。保存命令记录当前对象，普通目标的名称归根作用域（ROOT）管理。相同 ROOT 的后续事件可以复用该名称，换一个 ROOT 则有独立的同名目标。全局目标由本局所有 ROOT 共享。

| 用途 | 普通目标 | 全局目标 |
|---|---|---|
| 效果 · 保存或覆盖 | `save_event_target_as = ref` | `save_global_event_target_as = ref` |
| 条件 · 目标仍能定位 | `has_event_target = ref` | `has_global_event_target = ref` |
| 条件 · 当前对象就是该目标 | `is_event_target = ref` | `is_global_event_target = ref` |
| 作用域 · 切换到目标 | `event_target:ref = { ... }` | `global_event_target:ref = { ... }` |
| 效果 · 解除名称绑定 | `clear_event_target = ref` | `clear_global_event_target = ref` |

```txt
PRU = { save_event_target_as = ref }
619 = { save_global_event_target_as = city }

if = {
    limit = { event_target:ref = { tag = PRU } }
    event_target:ref = { set_variable = { score = 10 } }
}
clear_event_target = ref
clear_global_event_target = city
```

两类目标均随存档保存。重复保存同名目标会覆盖旧绑定，清除绑定会保留对象及其变量。国家按 TAG 定位，省份按省份编号定位，POP 按所在省份和 POP 编号定位。要求国家仍有领土时另加 `exists = PRU`。POP 合并、迁移或消失后可能无法定位。

目标失效时，目标条件返回假，目标效果跳过，引用该目标变量的算式求值失败。

### 变量作用域

变量存储数值。未定义的普通变量在运算中按 0 读取，赋值为 0 的变量仍满足 `has_variable`。

| 引用写法 | 读写位置 |
|---|---|
| `x`、`var:x`、`?x` | 当前国家、省份或 POP 的变量 |
| `root:x` | 根对象的变量，进入其他目标后仍指向原来的 ROOT |
| `global:x` | 全局共享变量 |
| `event_target:ref.x`、`global_event_target:ref.x` | 目标对象自己的变量。目标名和变量名之间用英文句点 |
| `native:x` | 当前国家的原版 `which = x` 变量 |
| `gui:x` | 当前国家的 Scripted GUI 整数变量，写入小数前需取整 |

```txt
set_variable = { x = 10 }
set_variable = { global:factor = 1.5 }
PRU = { set_variable = { y = "root:x * global:factor" } }
```

`game:` 前缀提供只读数值，可写在表达式和比较条件中。

| 可用作用域 | 只读数值 |
|---|---|
| 任意 | `game:year` 年、`game:month` 月、`game:day` 当月日期 |
| 国家 | `game:treasury` 国库、`game:research_points` 研究点、`game:leaders` 将领数、`game:capital` 首都省份编号 |
| 省份或 POP | `game:province_id` 当前省份编号 |
| POP | `game:pop_size` 当前群体人数 |

### 变量赋值与比较

| 类别 | 短写 | 完整写法 |
|---|---|---|
| 效果 · 赋值 | `set_variable = { x = 5 }` | `set_variable = { var = x value = 5 }` |
| 效果 · 计算后赋值 | `set_variable = { y = "x * 2" }` | `calculate_variable = { var = y expression = "x * 2" }` |
| 条件 · 已定义 | `has_variable = x` | `has_variable = { var = x }` |
| 条件 · 比较 | `check_variable = { x >= 5 }` | `check_variable = { var = x op = ge value = 5 }` |
| 效果 · 删除 | `clear_variable = x` | `clear_variable = { var = x }` |
| 效果 · 写入日志 | `log_variable = x` | `log_variable = { var = x }` |

`check_variable` 的两种写法都支持比较变量或表达式。完整写法省略 `op` 时按相等判断。

| 比较 | 相等 | 不等 | 大于 | 大于等于 | 小于 | 小于等于 |
|---|---|---|---|---|---|---|
| 符号 | `=` 或 `==` | `!=` | `>` | `>=` | `<` | `<=` |
| `op` 值 | `eq` | `ne` | `gt` | `ge` | `lt` | `le` |

**原版兼容**　`set_variable`、`change_variable`、`check_variable` 使用 `which` 和数字 `value` 时，沿用原版变量、比较语义和存档格式。新运算可通过 `native:x` 访问同一变量。原版变量只能赋 0 重置，不能用 `clear_variable` 删除。

```txt
set_variable = { which = x value = 5 }
multiply_variable = { native:x = 3 }
set_variable = { y = "native:x + 1" }
```

### 变量运算指令

下列均为**效果**，计算结果写回左侧变量。表中各行独立，`x` 表示原值。二元运算也可用 `{ var = x value = 2 }`，右侧可换成变量或带引号的算式。

| 语法 | 写回的值 |
|---|---|
| `add_to_variable = { x = 2 }` 或 `change_variable = { x = 2 }` | `x + 2` |
| `subtract_from_variable = { x = 2 }` | `x - 2` |
| `multiply_variable = { x = 2 }` | `x * 2` |
| `divide_variable = { x = 2 }` | `x / 2` |
| `modulo_variable = { x = 2 }` | `x % 2` |
| `power_variable = { x = 2 }` | `pow(x, 2)`，指数为 0 至 63 的整数 |
| `min_variable = { x = 100 }` | `min(x, 100)`，取较小值 |
| `max_variable = { x = 0 }` | `max(x, 0)`，取较大值 |
| `clamp_variable = { var = x min = 0 max = 100 }` | `clamp(x, 0, 100)`，限制在闭区间内 |
| `abs_variable = x` | `abs(x)`，绝对值 |
| `sqrt_variable = x` | `sqrt(x)`，非负数的平方根 |
| `floor_variable = x` | `floor(x)`，向下取整 |
| `ceil_variable = x` | `ceil(x)`，向上取整 |
| `round_variable = x` | `round(x)`，四舍五入，如 `round(-1.5)` 得 −2 |

### 表达式与动态参数

```txt
calculate_variable = { var = bonus expression = "round(clamp((x + 5) * 1.2, 0, 100))" }
money = var:bonus
```

- **表达式**用英文双引号包裹。先算括号、函数和一元正负号，再算 `* / %`，最后算 `+ -`，同级二元运算从左向右执行。上表中的函数均可嵌套。单个表达式最多 512 字节，解析嵌套深度上限为 32。
- **精度**为千分之一，扩展变量范围为 −1,000,000,000 至 1,000,000,000。输入最多三位小数，乘除每步都向零截断至三位，因此 `1 / 3 * 3` 得 0.999。原版变量和下列国家数值效果的范围为 −2,147,483.648 至 2,147,483.647。
- **错误处理**　除零、模零、数值溢出、负数开方或下限高于上限时，本次写入跳过，旧值保留。条件求值失败时返回假。已执行的效果不会自动撤销。在 `V2Extend.log` 中搜索 `flow:` 可查看报错和 `log_variable` 输出。

**传参规则**　先把公式结果写入变量，再将带前缀的引用传给下列参数。当前作用域用 `var:x`，其他作用域用 `root:x`、`global:x` 等。对象参数直接写 `event_target:ref` 或 `global_event_target:ref`。

| 效果 | 可传入的动态参数 |
|---|---|
| `money`、`prestige`、`research_points`、`leadership`、`plurality`、`badboy` | 国家作用域下的数值，如 `prestige = var:bonus` |
| `create_army` | `province`、`strength`、`units` 下各兵种的团数 |
| `transfer_army` | 接收国 `target`、`percentage`、筛选中的 `province` |
| `move_pop` | 来源省 `province`、目的省 `target`、`amount` 或 `percentage` |
| `convert_pop_amount`、`convert_pop_culture`、`convert_pop_religion` | 来源省 `province`、`amount` 或 `percentage` |

人数和团数必须为整数。兵种、职业、文化、宗教、将领 ID 等仍填写相应的脚本标识符。变量和目标随 `.v2` 存档保存，处理存档时请保留 `# athena_flow_v1` 注释。更多作用域和兼容规则见[脚本手册](docs/FLOW.md)。

## 军团生成、军队效忠与人口指令

V2Extend 0.20.0 起支持以下指令。效果写在事件的 `immediate`、`option` 或决议的 `effect` 中。0.21.0 起，部分字段可使用[动态参数](#表达式与动态参数)。`transfer_army` 和人口指令中的 `limit` 仅接受各自列出的筛选字段。需要判断国家条件或变量时，在指令外层使用 `if`。

### create_army 组建军团

**国家效果**　每次创建一支陆军军团。最简写法为 `create_army = { units = { infantry = 1 } }`。

```txt
create_army = {
    name = "First Corps"
    province = capital
    strength = 3000
    units = { infantry = 5 artillery = 4 hussar = 1 }
}
```

| 字段 | 类型与默认值 | 规则 |
|---|---|---|
| `units` | 至少一项兵种与团数 | `兵种键名 = 正整数`，总数 1 至 100 团。仅接受已加载的陆军兵种，每种写一次 |
| `strength` | 整数，默认 3000 | 每团初始人数，范围 1 至 100000。别名 `unit_value` |
| `province` | 省份编号，默认 `capital` | 必须属于当前国家。别名 `location` |
| `name` | 可选字符串 | 省略时由游戏命名 |
| `leader` | 可选历史将领 ID | 必须是在本国服役且空闲的在世陆军将领。指定将领不可用时整条效果跳过 |

兵种也可直接写在外层，如 `create_army = { infantry = 3 artillery = 2 unit_value = 1500 }`。初始总人数等于各兵种团数之和乘以 `strength`。生成部队不会自动扣减当地士兵 POP。

### set_leader_loyalty 设置效忠

**国家效果**　`loyalty` 是 Mod 自定义的派系 ID，区分大小写。可在历史将领预设或 `define_general`、`define_admiral` 中直接指定。游戏不会根据意识形态自动分配标签。

```txt
set_leader_loyalty = { id = officer_a loyalty = socialist }
```

`loyalty` 必填。定位将领时，从 `id = officer_a`（历史 ID）、`name = "A. Smith"`（唯一完整姓名）、`leader_id = 123`（原版数字编号）中选一项。

| 条件语法 | 判断范围 |
|---|---|
| `has_historical_leader = { id = officer_a loyalty = socialist }` | 当前国家是否拥有这名在世且符合效忠条件的将领 |
| `historical_leader_exists = { id = officer_a loyalty = socialist }` | 在所有国家中查找这名在世将领，可另加 `country = RUS` 限定归属 |

### transfer_army 移交军团

**国家效果**　从当前国家筛选陆军，将符合条件的整支军团及随军将领原地移交给目标国家。

```txt
transfer_army = {
    target = PRU
    percentage = 0.4
    limit = { province = 619 leader_loyalty = socialist }
}
```

| 字段 | 必填性与含义 |
|---|---|
| `target` | 必填。另一现存国家的 TAG 或国家目标。接收国须拥有有效首都，不能填 `REB` |
| `percentage` | 可选，默认 1。取值 0 至 1，最多三位小数，按符合条件的**军团数**计算 |
| `limit` | 可选。省略时纳入所有可移交的陆军。以下筛选字段可组合，须同时满足 |
| `limit` 内的 `province` | 军团当前驻扎的省份编号或 `capital` |
| `limit` 内的 `leader_loyalty` | 指挥官的派系 ID。未设置效忠的将领不会命中 |
| `limit` 内的 `leader_id` | 指挥官的**历史 ID**，如 `officer_a`。注意与 `set_leader_loyalty` 中的原版数字编号区分 |

按军团 ID 升序排列后，移交数量为合格军团数乘比例并四舍五入。海军、交战或运输中的军团等不参与移交。领土变更和宣战须另写效果。只调动将领并保留原军团时用 [`defect_leader`](#修改当前国家的将领)。

### POP 迁移与转化

**国家、省份或 POP 效果**　四条指令使用相同的筛选和数量字段。`target` 必填，别名为 `to`。下表每行都可以单独用在省份作用域中。

| 指令 | 最小写法 | `target` 的类型 |
|---|---|---|
| 迁移 | `move_pop = { target = 612 amount = 100 }` | 另一个有归属国的省份编号 |
| 转职 | `convert_pop_amount = { target = craftsmen amount = 100 }` | 职业键名 |
| 改变文化 | `convert_pop_culture = { target = french amount = 100 }` | 文化键名 |
| 改变宗教 | `convert_pop_religion = { target = protestant amount = 100 }` | 宗教键名 |

```txt
convert_pop_amount = {
    province = 619
    limit = { type = artisans culture = south_german religion = catholic }
    target = craftsmen
    amount = 1500
}
```

| 公共字段 | 规则 |
|---|---|
| `province` | 来源省份。国家作用域中填写省份编号或 `capital`，省份或 POP 作用域中可省略。`move_pop` 也接受 `from` |
| `limit` | 可选。用 `type`、`culture`、`religion` 筛选原职业、原文化、原宗教，未写的项不限 |
| `amount` | 正整数。本次最多处理的人数，符合条件的人数不足时按实际人数处理 |
| `percentage` | 0 至 1，最多三位小数。按符合条件的总人数乘比例并四舍五入 |

**`amount` 和 `percentage` 必须且只能填一项。** 对省份执行时，所有符合条件的 POP 共用本次数量。在具体 POP 作用域中只处理当前群体，放入 `any_pop` 会对每个群体分别计算。若只允许修改本国省份，应在外层先检查 `owns = 619` 等条件。原版的 `move_pop = 612` 标量写法仍走游戏原有逻辑。

执行结果可在 `V2Extend.log` 中搜索 `campaign:`。军团转移记录中的 `eligible` 和 `moved` 是合格与实际移交的军团数，人口记录中的 `changed` 是实际处理人数。更多筛选与合并规则见[军团和人口手册](docs/CAMPAIGN.md)。

## Scripted GUI 国家专属界面

布局与逻辑分文件定义，均使用 UTF-8。通过控件的 `name` 关联对应的条件和效果。

| 文件 | 语法 | 用途 |
|---|---|---|
| `interface/sg_*.gui` | `guiTypes = { containerWindowType = { name = panel ... } }` | 声明窗口、位置、大小和子控件 |
| `common/scripted_guis/*.txt` | `scripted_gui = { panel_logic = { window_name = panel ... } }` | `window_name` 须与窗口的 `name` 一致，`potential` 限制可用国家 |

若按钮定义为 `buttonType = { name = apply ... }`，在对应的窗口逻辑内写入以下两个块。

```txt
triggers = {
    apply_click_enabled = { check_variable = { points >= 1 } }
}
effects = {
    apply_click = {
        native = { set_variable = { score = gui:points } }
    }
}
```

`按钮名_click_enabled` 控制按钮是否可用，`按钮名_click` 定义点击效果。外层 `points` 是界面变量，可在文本中写 `[?points]` 显示。V2Extend 0.21.0 起，在 `native` 块内用 `gui:points` 读取同一整数，将其写入当前国家的事件变量 `score`。

界面变量和数组按国家存档。玩家通过窗口操作，AI 通过下方的策略定义执行。控件、数组、动态列表和决议页语法见[网页版手册](dist/SCRIPTED_GUI.html)和 [Markdown 手册](docs/SCRIPTED_GUI.md)。

### 窗口与按钮的绑定规则

窗口逻辑的 ID、布局中的窗口名、按钮名各有用途。以 `scripted_gui = { policy = { window_name = panel ... } }` 为例，`policy` 用来标识这组逻辑和它的 AI 冷却记录，`panel` 对应布局中 `containerWindowType` 的 `name`。动作名的前缀取自按钮本身的 `name`。

| 书写位置 | 字段 | 作用 |
|---|---|---|
| 窗口逻辑 | `potential = { tag = FRA }` | 指定哪些国家可使用这组逻辑 |
| 窗口逻辑 | `visible = { has_variable = unlocked }` | 条件不成立时隐藏整个窗口，同时阻止该窗口的 AI 动作 |
| 窗口逻辑 | `initially_visible = no` | 初次进入游戏时收起窗口。AI 仍可按策略执行 |
| `triggers` | `apply_visible = { ... }` | 控制 `apply` 控件是否出现 |
| `triggers` | `apply_click_enabled = { ... }` | 控制按钮是否可用。可见但不可用的按钮也不能被 AI 选择 |
| `effects` | `apply_click = { ... }` | 定义左键动作。玩家与 AI 执行同一个效果块 |
| `effects` | `apply_right_click = { ... }` | 单独定义右键动作。AI 需要在 `ai` 中单独列出这个动作名 |

可组合 `alt`、`ctrl`、`shift`、`right`，例如 `apply_ctrl_right_click`。若已定义通用的 `apply_click_enabled`，它优先于组合键的专用启用条件。如果左键和右键都需要各自独立的启用条件，可将两个动作拆成两个按钮。

### 界面变量与事件变量互通

同一国家可以同时拥有同名的界面变量和事件变量。读取时先看脚本所在的位置。

| 所在位置 | 读取界面变量 `points` | 读取事件变量 `points` |
|---|---|---|
| 布局文本 | `text = "点数 [?points]"` | 先将值写入界面变量，再用文本引用 |
| GUI 条件 | `check_variable = { points >= 1 }` | `native = { check_variable = { points >= 1 } }` |
| 事件、决议或 `native` 内 | `gui:points` | `var:points` |

界面变量只存整数。要把带小数的事件变量传给界面，可在事件效果中写 `set_variable = { gui:points = "floor(points)" }`。反向写入时用 `set_variable = { points = gui:points }`。当变量未定义时，读取到的 0 和已赋值的 0 数值相同，可用 `has_variable` 检查是否已定义。

### AI 按钮策略

V2Extend 0.22.0 起，在 `common/scripted_guis/*.txt` 的单个窗口逻辑内添加 `ai`，与 `window_name`、`triggers`、`effects` 同级。**默认关闭**。只有列入 `ai` 的点击动作才允许 AI 执行，玩家继续使用原来的按钮。修改 AI 配置后请完全退出并重启游戏。

```txt
ai = {
    cooldown_days = 30
    trigger = { check_variable = { money >= 100 } }

    invest_click = {
        weight = 3
        trigger = { war = no }
    }
    reserve_click = { weight = 1 }
}
```

| 字段 | 写法与含义 |
|---|---|
| `ai` 内的 `trigger` | 可选。整个窗口共用的额外条件，使用 Scripted GUI 条件语法 |
| `cooldown_days` | 可选，1 至 365000 的整数。省略时，每个 AI 国家在该窗口逻辑中整局最多成功选择一次。填写时，同一窗口的所有动作共用冷却 |
| `invest_click` 等 | 名称须对应 `effects` 中已定义的按钮动作。可指定 `_right_click`、`_ctrl_click` 等已有动作。不能指定 `on_close` |
| 动作内的 `trigger` | 可选，只对该动作追加条件。原有按钮的显示和启用条件仍须满足 |
| `weight` | 每个动作必填。使用 0 至 1000000000 的整数或 `var:变量名`。缺失的变量、零值和负的变量值都不参与选择 |
| `grid` | 动态列表按钮必填，写 `dynamic_lists` 中的网格名。静态按钮省略。当前支持 `change_scope = no` 的列表 |

两个动作均可用时，上面的权重使投资和储备的选择概率分别为 75% 和 25%。如果战时只有储备符合条件，AI 只会选储备。若所有权重都为 0 或条件均不满足，本次不执行，也不开始冷却。权重只在同一窗口的候选动作之间比较。

**执行时机**　游戏检查 AI 政治决议时，Athena 对每个已配置的窗口逻辑至多选择一个动作。冷却天数是最短间隔，实际执行日期取决于原版检查时机。按国家 TAG 和窗口逻辑 ID 保存上次成功日期，存读档不重置。选择过程使用国家、逻辑 ID 和游戏日期，同一天重复检查不会重新抽签。

**作用域**　AI 在自己的国家执行现有 `effects`，复用 `potential`、`visible`、父窗口和控件的可见条件、`按钮名_click_enabled`。无需打开窗口、切换面板或滚动列表。脚本含 `ai = no` 的限制仍有效。已有的 `native` 效果也会执行，请将资金、目标和一次性标志等检查写在效果之前。已执行的原版效果不会自动回滚。

在 `V2Extend.log` 中搜索 `scripted_gui: AI`，可看到启用的窗口数量和实际执行的国家、动作、日期编号及行号。静态按钮的 `row=-1`，列表行号从 0 开始。已验证 3.04 汉化版单机，未验证多人同步。

### 动态权重与列表行

**权重从哪里读**　`weight = var:priority` 先查当前计算中的临时变量，再查本国的界面变量。要根据游戏状态计算权重，可在该动作的 `trigger` 内写 `set_temp_variable`。下面的片段放在 `ai` 块内，要求 `effects` 已定义 `reserve_click`。

```txt
reserve_click = {
    trigger = {
        set_temp_variable = { priority = 1 }
        if = {
            limit = { check_variable = { money < 500 } }
            set_temp_variable = { priority = 4 }
        }
    }
    weight = var:priority
}
```

这段逻辑把国库不足 500 时的储备权重从 1 提高到 4。若另一个合格动作权重为 3，储备的选择概率就从 1/4 变为 4/7。为权重计算定义的临时变量仅在该动作的筛选中有效。

**让每一行独立参与选择**　在窗口逻辑中用 `dynamic_lists` 将网格绑定到数组。下例要求布局中有 `projects` 网格和 `project_row` 行模板，模板里有一个名叫 `pick` 的按钮。数组 `costs` 存放正整数费用。

```txt
dynamic_lists = {
    projects = {
        array = costs
        entry_container = project_row
        index = row_index
        value = row_cost
        change_scope = no
    }
}
triggers = {
    pick_click_enabled = {
        check_variable = { row_cost > 0 }
        check_variable = { money >= row_cost }
    }
}
effects = {
    pick_click = {
        set_variable = { selected_cost = row_cost }
        remove_from_array = { array = costs index = row_index }
    }
}
ai = {
    cooldown_days = 30
    pick_click = { grid = projects weight = 1 }
}
```

`row_index` 从 0 开始，`row_cost` 是这一行的数组值。每个合格行各有一份权重，例如三行均符合条件、另有一个权重为 1 的普通按钮时，四个候选项各占 1/4。示例只记录所选费用并删除该行。若要实际扣款，需另写国家效果。

### AI 条件排查

| 现象 | 检查项 |
|---|---|
| 玩家能点，AI 从未执行 | 确认 `ai` 与 `effects` 同级，动作名完全一致，且没有 `ai = no`、国家标签或父窗口条件排除该国 |
| AI 只执行一次 | 省略 `cooldown_days` 时每国每个窗口逻辑只执行一次。需要反复选择时指定正整数天数 |
| 动态权重总是 0 | 确认所引用的是 GUI 变量或临时变量。事件变量应先通过 `gui:` 写入本国界面变量 |
| 列表动作没有候选行 | 核对 `grid`、数组和行模板名。检查数组是否为空、行按钮是否启用，以及 `change_scope` 是否为 `no` |
| 改动后仍执行旧规则 | 完全退出游戏后重新启动。查看 `V2Extend.log` 中的 `scripted_gui:` 记录，检查文件名、行号及无法绑定的动作 |

## 历史将领与专属特质

V2Extend 0.17.0 扩展了原版的 `define_general` 和 `define_admiral`：

- 任命时可以直接填写 `portrait`、`birth_date` 或 `age`、`death_date` 和 `prestige`；
- 指定 `death_date` 后，将领在该日期前不会随机死亡。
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

- 预设可使用的字段：`name`（必填）、`country`、`type`（`general` 为陆军，`admiral` 为海军，默认 `general`）、`portrait`、`birth_date` 或 `age`（二选一）、`death_date`（可写 `none`）、`personality`、`background`、`prestige`、`loyalty`（0.20.0 起）。
- `historical_id` 即 `common/historical_leaders/*.txt` 中预设的名字，区分大小写，长度为 1 至 96 个字符，可使用英文字母、数字、下划线、连字符和点；同一 ID 在每局游戏中只能登场一次。
- 不写 `historical_id` 时，只有姓名、军种和登场国家恰好匹配一份预设才会自动关联。同名或同条件有多个预设时请显式填写 `historical_id`；找不到匹配时保持原版任命行为。
- 在 `define_general` / `define_admiral` 块中明确写出的字段会覆盖预设字段；也可以完全不使用预设，直接填写肖像、`birth_date` 或 `age`、`death_date`、`prestige`。历史人物预设省略生日和年龄时按登场日 30 岁计算。
- `prestige` 范围为 0 到 1，最多三位小数；`0.25` 表示 25%。日期写成 `年.月.日`，游戏按每年 365 天计算。

### 修改当前国家的将领

下列效果在当前国家中查找将领。请从 `id`（历史 ID）、`name`（完整姓名）或 `leader_id`（当前存档里的原版编号）中**选一个**指定目标。`leader_id` 会随存档变化，示例中的 `123` 为占位值，使用时请换成实际编号。

| 效果 | 示例 | 说明 |
|---|---|---|
| 修改效忠 | `set_leader_loyalty = { id = RUS_ORLOV loyalty = loyalist }` | 设置[效忠派系](#set_leader_loyalty-设置效忠)，可用于军团筛选。 |
| 调整特质 | `set_leader_traits = { id = RUS_ORLOV background = innovative_tactician }` | 至少填写 `personality` 或 `background` 之一，未填写的槽保持原状。`no_personality` / `no_background` 恢复该槽的默认项。 |
| 更换肖像 | `set_leader_portrait = { name = "Prince Vasilchikov" portrait = russian_general_2 }` | 可使用原版肖像名，或 `gfx/interface/leaders/` 下的自定义 DDS 路径（可省略该前缀与扩展名）。文件缺失、越界或 DDS 无效时原图不变。 |
| 改定死亡日期 | `set_leader_death_date = { leader_id = 123 death_date = 1840.7.1 }` | 指定日期前阻止原版随机死亡，到期时移除将领；写 `none` 取消指定日期及保护。指定今天或过去的日期会立即生效；早于出生日期的值无效。 |
| 叛变 | `rebel_leader = { name = "Ivan Paskevich" }` | 将领转入叛军 `REB`。也可简写为 `rebel_leader = RUS_ORLOV` 或使用 `leader_id`。 |
| 投奔外国 | `defect_leader = { id = RUS_SOKOLOV target = FRA }` | 转到 `target` 指定的另一国家；转入 `REB` 请使用 `rebel_leader`。 |

使用 `rebel_leader` 或 `defect_leader` 时，将领会卸任原部队的指挥职务，**部队仍属于原国家**。要让将领带队投奔另一国，见[`transfer_army`](#transfer_army-移交军团)。历史 ID 和人物经历会保留。此后修改该将领的肖像或特质时，请在新归属国的作用域中执行。

按姓名查找会忽略首尾空格和制表符，中间的空格及拼写必须与游戏内完整姓名一致。`set_leader_traits`、`set_leader_portrait`、`set_leader_death_date`、`set_leader_loyalty`、`rebel_leader`、`defect_leader` 遇到重名时不执行；`kill_leader_name` 遇到重名时处理名单中的第一位。要区分同名将领，请在上表的修改效果中使用 `id` 或 `leader_id`。

### 条件查询

| 条件 | 查询范围 |
|---|---|
| `has_leader_named = "Prince Vasilchikov"` | 当前国家名单中能否按完整姓名找到唯一一名将领，适用于原版和随机将领。 |
| `has_historical_leader = RUS_ORLOV` | 当前国家拥有这名在世的历史将领。 |
| `historical_leader_exists = RUS_SOKOLOV` | 全局查询这名历史将领是否仍在世；可在块内用 `country` 限定当前归属。 |
| `historical_leader_has_appeared = RUS_ORLOV` | 这局游戏中是否曾登场，包括已经死亡、叛变或投奔外国的人物；只接受历史 ID。 |

`has_historical_leader` 和 `historical_leader_exists` 也支持块形式，块内条件需要同时满足。`age` 和 `max_age` 是包含边界的年龄下限与上限；还可用 `type`、`personality`、`background` 精确匹配，用 `loyalty` 筛选效忠派系，或用 `rebelled = yes/no`、`defected = yes/no` 检查是否有过加入叛军或投奔他国的经历。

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

- `src/sg_*.h`、`src/sg_*.cpp` 和 `src/sg_paint.inl` 负责 Scripted GUI 的布局、脚本、原版条件与效果、输入、显示和存档。`build.cmd` 运行解析和逻辑测试。`tests/render.cmd --scripted` 在独立的 D3D9 窗口中测试法俄示例，模拟国家数据及原版效果。
- 使用 Visual Studio 的 C++ x86 构建工具（含 `vcvars32`），在仓库根目录运行 `build.cmd`。脚本会编译加载器、示例插件、V2Extend 和启动器，产物输出到 `dist/`，并运行 `tests/test.cpp` 的单元测试。
- `src/campaign.h` 和 `src/campaign_native.cpp` 负责军团与 POP 指令的参数校验和执行。将领效忠、比例分配和人数限制的测试见 `tests/campaign.h`。
- `src/flow_*.h` 和 `src/flow_native.cpp` 负责表达式求值、变量和目标存档、分支编译与游戏调用。`tests/flow.h` 随主测试运行。
- `src/sg_ai.h` 负责 AI 候选动作筛选、加权选择和冷却判断。`tests/sg_ai.h` 覆盖错误配置、按钮条件、动态行、权重和读档恢复。
- `tests/test.cpp` 覆盖动态地图标签、Cosmetic Tag 定义与存档、历史将领与专属特质、国家政体旗帜、文本标记、脚本重写、加载器配置及超事件界面；另行运行 `tests/flags.cmd` 可执行 `tests/flags.cpp` 的国旗图层布局、D3D9 像素、Cosmetic Tag 切换与回退测试（需要 `build/qa` 下的测试资源）。
- 主要源码：`src/historical_leaders.h`、`src/leader_*.cpp/h` 负责历史人物、原生将领、肖像、特质池、运行时效果与存档；`src/cosmetic_tags.h` 解析预设与存档，`src/country_customization.cpp` 处理外观效果、条件、说明和游戏内显示；`src/map_font.cpp` 补充 Cosmetic Tag 所需地图字形；`src/government_flags.cpp` 负责国旗图层与动态覆盖；`src/dynamic_names.cpp` 负责动态地名；`src/build_factory_state.cpp` 负责指定地区建厂；`src/ruling_party.cpp` 负责执政党与效果工厂分发。
- `dist/Athena/plugins/V2Extend.dll` 是插件本体；`Athena-1.0.zip` 是包含加载器与 V2Extend 的发布包。可在[示例 Mod](#示例-mod)中查看各专项脚本。

## 版本记录

- **V2Extend 0.22.0**（2026-12-26）新增 [Scripted GUI 的 AI 按钮策略](#ai-按钮策略)，支持显式授权、条件、相对权重、动态列表和按国家保存冷却进度。
- **V2Extend 0.21.0**（2026-12-26）新增[条件分支、事件目标和变量运算](docs/FLOW.md)，支持跨作用域读写变量和向效果传入动态参数。
- **V2Extend 0.20.0**（2026-12-26）新增[军队效忠、整编军团与人口指令](docs/CAMPAIGN.md)，支持按派系或比例移交军团。
- **V2Extend 0.19.0**（2026-12-25）新增 [Scripted GUI](docs/SCRIPTED_GUI.md) 的窗口、按钮与动态列表语法。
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
