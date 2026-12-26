# Athena 脚本手册 · 条件分支、事件目标与变量运算

需要《维多利亚 2》3.04 汉化版和 V2Extend 0.21.0 或更高版本。通过 `AthenaLauncher.exe` 启动后，在 `V2Extend.log` 中核对插件版本。本版的启动记录为 `V2Extend 0.22.0 / 3.04 CN active`。修改 Mod 脚本后重新启动游戏。

## 先跑一个例子

把下面这段放进一个国家事件的 `option`，保留选项原有的 `name`。五批机床每批 60 英镑，满五批打九折。付款发生在当前国家，收款发生在之前保存的普鲁士目标。

```text
hidden_effect = {
    PRU = { save_event_target_as = order_seller }
    set_variable = { order_count = 5 }
    if = {
        limit = { check_variable = { order_count >= 5 } }
        set_variable = { order_rate = 0.9 }
    }
    else_if = {
        limit = { check_variable = { order_count >= 3 } }
        set_variable = { order_rate = 1 }
    }
    else = { set_variable = { order_rate = 1.1 } }

    calculate_variable = { var = bill expression = "round(order_count * 60 * order_rate)" }
    if = {
        limit = {
            exists = PRU
            has_event_target = order_seller
            check_variable = { game:treasury >= var:bill }
        }
        set_variable = { cost = "-bill" }
        money = var:cost
        event_target:order_seller = { money = root:bill }
        log_variable = bill
        clear_event_target = order_seller
    }
    else = { set_country_flag = order_pending }
}
```

把它放在奥地利事件中，国库足够时会向普鲁士划款 270 英镑。将 `order_count` 改为 3，账单为 180 英镑。完整演示把签约和付款拆成两个事件，还用订单量计算工人培训名额。演示包中可直接打开 `mod/AthenaFlow/events/contract.txt` 和 `mod/AthenaFlow/decisions/contract.txt`。

## 1. 条件分支

在事件选项、决议的 `effect` 等效果位置写 `if`。在 `trigger`、`potential`、`allow` 和分支的 `limit` 中直接写条件。支持事件和决议脚本，以及 `on_actions.txt` 中原本允许相应条件或效果的位置。Scripted GUI 的按钮可在 `native = { ... }` 里使用这套效果语法。

- 每个 `if` 和 `else_if` 的第一项必须是非空的 `limit = { ... }`。同级条件默认都要满足，可混用原版条件、`AND`、`OR`、`NOT`、变量和目标判断。
- 从上往下检查，只执行首个符合条件的分支。没有命中时才进入可选的 `else`。两个独立的 `if` 会分别判断。
- `else_if` 也可写作 `elseif`。分支请连续书写，中间可以放注释。可嵌套，建议统一使用上例的同级格式。
- 未选中的分支不会执行效果。所有分支都在加载时解析，语法错误仍需修正。独立的 `else`、空 `limit`、重复 `limit` 等会被报告。
- 默认悬浮提示可能显示脚本关键字。可配合 `custom_effect_tooltip` 和 `hidden_effect` 给玩家写中文效果说明。

```text
if = {
    limit = {
        tag = AUS
        OR = {
            has_country_flag = industrial_program
            check_variable = { industry_score >= 50 }
        }
        NOT = { has_country_flag = grant_paid }
    }
    if = {
        limit = { check_variable = { game:year >= 1850 } }
        set_variable = { grant = 300 }
    }
    else = { set_variable = { grant = 100 } }
    money = var:grant
    set_country_flag = grant_paid
}
```

## 2. 保存和使用事件目标

目标给一个游戏对象起名，后面的脚本可以切换到该对象执行条件或效果。**保存的是执行保存命令时所在的作用域**。例如在奥地利事件的 `PRU = { ... }` 里保存，目标指向普鲁士。

| 用途 | 当前根作用域专用 | 全局共享 |
| --- | --- | --- |
| 保存或覆盖当前对象 | `save_event_target_as = seller` | `save_global_event_target_as = seller` |
| 检查目标能否找到 | `has_event_target = seller` | `has_global_event_target = seller` |
| 检查当前对象是否就是目标 | `is_event_target = seller` | `is_global_event_target = seller` |
| 进入目标作用域 | `event_target:seller = { ... }` | `global_event_target:seller = { ... }` |
| 解除名称绑定 | `clear_event_target = seller` | `clear_global_event_target = seller` |

**目标何时失效**　普通目标按根作用域（ROOT）分别保存。若事件从奥地利发起，后续同样以奥地利为根的另一个事件仍能取到该目标，其他国家可以使用同名目标。切换根对象后需要共享一个目标时，请使用全局版本。两类目标都随存档保留，直到覆盖、清除或对象无法定位。若只用一次，请在事件结束前主动清理。清除目标不会删除对象本身或其变量。

| 对象 | 定位方法 | 使用提醒 |
| --- | --- | --- |
| 国家 | 国家 TAG | 已亡国的 TAG 仍可能存在于数据库。要求现存国家时另加 `exists = PRU` 等检查。 |
| 省份 | 省份 ID | 所属国可能改变。要求本国所有时另加 `owns = 619` 等检查。 |
| POP | 所在省份 ID 和 POP ID | 迁移、合并、消失后可能找不到原对象。执行前检查目标，必要时重新选择。 |

目标不存在时，作为条件返回假，作为效果跳过，直接引用它的变量计算会失败。遍历中对同一名称多次保存，最终保留最后一次成功保存的对象。

```text
# 事件 A 的效果
PRU = {
    save_event_target_as = supplier
    set_variable = { stock = 19 }
}
619 = {
    save_event_target_as = workshop
    set_variable = { local_tax = 5.5 }
}

# 事件 B 的效果，沿用同一个根国家
if = {
    limit = {
        has_event_target = workshop
        event_target:supplier = { tag = PRU check_variable = { stock >= 1 } }
    }
    set_variable = { total = "event_target:supplier.stock + event_target:workshop.local_tax" }
    event_target:supplier = { subtract_from_variable = { stock = 1 } }
    log_variable = total
}
```

在这个例子中，根国家记录的 `total` 为 24.5，普鲁士的库存变为 18。目标作用域执行完毕后会回到外层。

## 3. 变量、比较和运算

变量与目标的名字区分大小写，长度 1 至 80 个字符，可使用英文字母、数字、下划线，首字符不能是数字。给公共脚本加 Mod 前缀可减少重名。这里的变量用于数值，国家、省份、POP 请用事件目标保存。

| 写法 | 读写位置 |
| --- | --- |
| `x`、`var:x`、`?x` | 当前国家、省份或 POP 自己的变量 |
| `root:x` | 当前事件或决议的根对象，在目标作用域中仍可用 |
| `global:x` | 本局游戏共享 |
| `event_target:seller.x` | 普通目标对象自己的变量 |
| `global_event_target:seller.x` | 全局目标对象自己的变量 |
| `gui:x` | 当前国家的 Scripted GUI 整数变量 |
| `native:x` | 当前国家原版 `which = x` 变量 |
| `game:treasury` 等 | 只读游戏数值，见下表 |

普通变量未定义时，表达式按 0 计算。用 `has_variable = x` 区分“从未赋值”和“值为 0”。在原版数值效果、军团和 POP 参数中引用当前变量请明确写 `var:x`。

```text
set_variable = { base = 12.75 }
set_variable = { global:factor = 3 }
calculate_variable = { var = budget expression = "(base + 2.25) * global:factor / 2" }
if = {
    limit = {
        has_variable = budget
        check_variable = { budget >= 22.5 }
        check_variable = { var = budget op = lt value = 30 }
    }
    set_variable = { gui:shown_budget = "floor(budget)" }
}
log_variable = budget
clear_variable = base
```

`budget` 为 22.5，界面得到整数 22。比较条件可写 `=`、`!=`、`<`、`<=`、`>`、`>=`。长格式的 `op` 依次为 `eq`、`ne`、`lt`、`le`、`gt`、`ge`。右侧也可写变量或带引号的表达式。

### 直接修改变量

下表每行都是独立示例。需要用到旧值的指令，在普通变量尚未定义时从 0 开始计算。

| 指令 | 作用 |
| --- | --- |
| `set_variable = { x = 10 }` | 赋值。也可写 `set_variable = { var = x value = 10 }` |
| `calculate_variable = { var = x expression = "a * b + 1" }` | 将表达式结果写入 x |
| `add_to_variable = { x = 3 }` | 加 3，也可用 `change_variable` |
| `subtract_from_variable = { x = 3 }` | 减 3 |
| `multiply_variable = { x = 2 }` | 乘 2 |
| `divide_variable = { x = 2 }` | 除以 2 |
| `modulo_variable = { x = 5 }` | 取除以 5 的余数 |
| `power_variable = { x = 2 }` | 平方 |
| `min_variable = { x = 100 }` | 在 x 和 100 中取较小值 |
| `max_variable = { x = 0 }` | 在 x 和 0 中取较大值 |
| `clamp_variable = { var = x min = 0 max = 100 }` | 将 x 限制在闭区间 [0, 100] |
| `abs_variable = x`、`sqrt_variable = x` | 取绝对值、开平方 |
| `floor_variable = x`、`ceil_variable = x`、`round_variable = x` | 向下取整、向上取整、四舍五入 |
| `clear_variable = x` | 删除扩展变量 |
| `log_variable = x` | 将变量当前值写入 V2Extend.log |

### 表达式和精度

复杂公式放在英文双引号里。先算括号和正负号，再算 `* / %`，最后算 `+ -`。同级从左往右。支持 `abs(x)`、`floor(x)`、`ceil(x)`、`round(x)`、`sqrt(x)`、`min(a,b)`、`max(a,b)`、`clamp(x,lo,hi)`、`pow(x,n)`。

- 采用千分位定点数，范围为 −1,000,000,000 至 1,000,000,000。输入最多三位小数。乘除每步都向零截至三位，故 `1 / 3 * 3` 得 0.999。平方根向下保留三位。`round(-1.5)` 得 −2。
- 指数必须是 0 至 63 的整数。单个表达式最多 512 字节，解析嵌套深度上限 32。长公式可拆成多个变量。
- 除零、模零、溢出、负数开方、上下限颠倒或引用无效目标时，当前写入会跳过，旧值不变。条件求值失败时返回假。之前已成功执行的效果不会撤销。涉及多国转账时请在扣款前检查所有目标、金额和支付能力。

### 直接读取游戏数据

| 作用域 | 可用值 |
| --- | --- |
| 游戏日期 | `game:year` 年、`game:month` 月、`game:day` 当月第几日 |
| 国家 | `game:treasury` 国库、`game:research_points` 研究点、`game:leaders` 将领数量、`game:capital` 首都省份 ID |
| 省份、POP | `game:province_id` 所在省份 ID |
| POP | `game:pop_size` 人数 |

```text
619 = {
    any_pop = {
        limit = { type = craftsmen }
        save_event_target_as = worker
        set_variable = { root:last_size = game:pop_size }
    }
}
if = {
    limit = { has_event_target = worker }
    event_target:worker = { set_variable = { root:now_size = game:pop_size } }
}
```

多组工匠满足条件时，这段记录最后一组。要统计总人数，可先在根国家将 `total_workers` 设为 0，再在 `any_pop` 内使用 `add_to_variable = { root:total_workers = game:pop_size }`。

## 4. 原版变量、界面和效果参数

原版含 `which` 和数字 `value` 的 `set_variable`、`change_variable`、`check_variable` 仍按游戏原有规则读写和比较。扩展计算可以操作原版变量。要明确判断相等，请用 `check_variable = { native:fund = 15 }`。原版变量请赋值 0 来重置。

```text
set_variable = { which = fund value = 5 }
multiply_variable = { which = fund value = 3 }
set_variable = { subsidy = "native:fund * 10" }
money = var:subsidy
set_variable = { gui:subsidy = "round(subsidy)" }
```

这个例子把原版 `fund` 从 5 改到 15，国库和界面使用 150。Scripted GUI 原有条件及效果写法不变。按钮的 `native` 块可通过 `gui:` 与界面共享当前国家的整数。写入小数前应主动取整。

**可以接收动态值的参数**

| 命令 | 可写变量或目标的字段 |
| --- | --- |
| 国家数值效果 | `money`、`prestige`、`research_points`、`leadership`、`plurality`、`badboy` 的数值 |
| `create_army` | `province`、`strength`、`units` 内各兵种的团数 |
| `transfer_army` | 国家 `target`、`percentage` |
| `move_pop` | 来源 `province`、目的省 `target`、`amount` 或 `percentage` |
| `convert_pop_amount`、`convert_pop_culture`、`convert_pop_religion` | 来源 `province`、`amount` 或 `percentage` |

请先把公式结果写入变量，再把变量传给相应参数。国家数值效果和原版变量受 32 位千分位数值范围限制（−2,147,483.648 至 2,147,483.647）。军团与人口指令仍执行原有范围校验，人数和团数要用整数，比例用 0 至 1。兵种名、职业、文化、宗教、将领 ID 等仍用脚本标识符。其余原版字段没有统一替换功能。

```text
619 = { save_event_target_as = city }
set_variable = { batches = 3 }
set_variable = { places = "batches * 500" }
convert_pop_amount = {
    province = event_target:city
    limit = { type = artisans }
    target = craftsmen
    amount = var:places
}
set_variable = { regiments = "clamp(batches, 1, 6)" }
create_army = {
    province = event_target:city
    strength = var:places
    units = { infantry = var:regiments artillery = 1 }
}
clear_event_target = city
```

## 5. 存档与排查

- 变量和目标保存在同一个 `.v2` 存档的 `# athena_flow_v1` 注释里。数值以千分之一为单位，例如 22500 代表 22.5。原版变量和 GUI 变量沿用各自的存档方式。使用会删除注释的外部工具或不加载插件重新存档，可能丢失扩展数据。
- 在游戏目录下打开 `V2Extend.log` 搜索 `flow:`。用 `log_variable = bill` 输出当前值。读档时可看到恢复的变量和目标数量。运行时同一条指令的重复错误只记录首次。
- 条件未命中时依次检查根对象、变量前缀、目标是否有效、比较符和作用域。部分原版条件或效果仅在特定作用域有效。看到 `incomplete` 时请检查对应分支中的脚本能否由游戏读取。
- 这版已在 3.04 汉化版单机验证。其他可执行文件版本和多人同步尚未验证。
