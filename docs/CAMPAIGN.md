# V2Extend 0.20.0 · 军团、效忠和人口

适用版本为 32 位《维多利亚 2》3.04 汉化版。下列指令写在事件的 `immediate`、`option` 或决议的 `effect` 里。扩展只在脚本执行时查找对应军队和人口。示例中的数字和国家标签来自 1836 年剧本。事件、决议及本地化文件使用游戏编码，汉化版中文用 CP936。

## 一键创建军团

在国家作用域执行。下面的指令会在首都创建一个共 30,000 人的陆军军团，内含 5 个步兵团、4 个炮兵团和 1 个骠骑兵团。

```txt
create_army = {
    name = "Volunteer Corps"
    province = capital
    strength = 3000
    units = {
        infantry = 5
        artillery = 4
        hussar = 1
    }
}
```

- `province` 可写本国省份编号，省略时取首都。`location` 也可用。
- `name` 省略时由游戏命名。可选的 `leader` 填已经登场、在本国服役且空闲的历史陆军将领 ID。指定将领不可用时跳过整条指令。
- `units` 中的数值是团数。使用当前 Mod 实际加载的陆军兵种键名。也可直接写在外层，如 `create_army = { infantry = 3 artillery = 2 cavalry = 1 unit_value = 1500 }`。单次最多 100 个团。同一键只写一次。未识别的兵种、舰船或非法数量会在建军前被拒绝。
- `strength` 或 `unit_value` 指每团初始人数，默认 3,000，范围 1 至 100,000。原版补员、损耗和强度上限仍然生效。按原版事件增援的方式生成，不会按人数扣除本地士兵 POP，也没有自动征募本地兵源。要模拟征兵成本，可另外编写条件和效果。

## 将领效忠与军队易主

```txt
define_general = {
    historical_id = oms_officer
    name = "M. Orlov"
    loyalty = socialist
    age = 37
}
create_army = {
    name = "Omsk Corps"
    province = 1064
    leader = oms_officer
    units = { infantry = 5 artillery = 4 hussar = 1 }
}
```

`loyalty` 是 Mod 自定义的派系 ID，区分大小写。也能写入 `common/historical_leaders/*.txt` 的将领定义。没有标签的将领不会命中效忠筛选。系统不会根据 POP 的意识形态、将领姓名或国家政体自行推断效忠对象。

```txt
set_leader_loyalty = { id = oms_officer loyalty = socialist }
set_leader_loyalty = { name = "Another Officer" loyalty = loyalist }
```

每条指令按历史 `id`、唯一的 `name` 或原版数字 `leader_id` 三选一定位将领。条件可写为 `has_historical_leader = { id = oms_officer loyalty = socialist }`。将领详情显示效忠标签。存档沿用 Athena 将领注释，兼容没有效忠字段的旧记录。

### 按派系倒戈

下列指令要求 RUT 已拥有有效首都和领土。在俄罗斯执行时，只有驻扎在 1064 且指挥官效忠 socialist 的合格陆军会倒戈。

```txt
transfer_army = {
    target = RUT
    limit = { province = 1064 leader_loyalty = socialist }
}
```

### 按比例分兵

```txt
transfer_army = { target = PRU percentage = 0.40 }
```

先筛选合格军团，按原版军团 ID 升序排列，再按军团数量乘比例四舍五入。5 个合格军团的 40% 会移交 2 个。各军团规模可以不同，实际兵力占比会有差异。省略比例表示全部。比例接受 0 至 1，最多三位小数。可与 `limit` 合用。

- `limit` 仅支持 `province`、`leader_loyalty`、`leader_id`，多个条件需同时满足。这里的 `leader_id` 填历史将领的字符串 ID，例如 `oms_officer`。无将领的军团可参加没有将领条件的比例划分。
- 现有军团原地转移，保留团、当前人数、兵源关系和随军将领，按接收国刷新兵种属性。历史将领会登记为已投奔。海军、交战或运输中的军团，以及存在部分移动或其他控制状态的军团会被排除。建议先让参与部队停下，并在宣战前执行。目标须是另一个已存在的普通国家。原版没有 SOV 时应换成已定义的标签。
- AI 可以随后拆编、调动和裁军，原版割让省份也会影响当地兵源。普通骑兵 `cavalry` 在测试中出现过 AI 接收后被裁减的情况。检查转移结果时可暂停并查看日志中的 `eligible`、`moved`、`regiments` 和 `men`。
- `transfer_army` 只转移部队。脚本控制领土、开战和战争目标。独立演示事件 `982450` 先在俄罗斯境内组建军团，再把 1064 和 1063 割让给 RUT，设立首都、执行倒戈，最后以原版 `civil_war` 宣战。换成自己的剧本时，请同时修改事件触发条件和国家标签。

## 按人数迁移和转化 POP

可在国家作用域指定 `province = 619`，也可把指令写进 `619 = { ... }` 省份作用域。在具体 POP 作用域只处理当前 POP。在 `any_pop` 中，每次执行会单独计算人数。要限制一个省的总人数，直接对省执行一次。

```txt
convert_pop_amount = {
    province = 619
    limit = { type = artisans culture = south_german religion = catholic }
    target = craftsmen
    amount = 1234
}
convert_pop_culture = {
    province = 619
    limit = { type = craftsmen culture = south_german }
    target = french
    amount = 321
}
convert_pop_religion = {
    province = 619
    limit = { type = craftsmen culture = french }
    target = protestant
    amount = 123
}
move_pop = {
    province = 619
    limit = { type = craftsmen culture = french religion = protestant }
    target = 612
    amount = 100
}
```

以上四条在奥地利开局暂停时依次执行。最终维也纳新增 913 名南德意志天主教工人、198 名法国天主教工人和 23 名法国新教工人。另有 100 名法国新教工人迁到因斯布鲁克。四组共 1,234 人。每条指令都重新按条件查找，若省里已有符合条件的人，他们也可能被选中。

| 指令 | target 含义 | 其余属性 |
|---|---|---|
| `move_pop` | 有所属国的目标省份编号或 `capital` | 保留文化、宗教，农民与劳工按目标省资源类型适配 |
| `convert_pop_amount` | 职业键名，如 `craftsmen` | 保留省份、文化、宗教。与本地资源类型冲突的农民或劳工目标会跳过 |
| `convert_pop_culture` | 文化键名，如 `french` | 保留省份、职业、宗教 |
| `convert_pop_religion` | 宗教键名，如 `protestant` | 保留省份、职业、文化 |

- `amount` 与 `percentage` 必须二选一。人数按存档里的 POP 规模计算。每条命令按原版列表顺序分配总名额，用尽即停。人数不足时只处理可用人数。比例按全部匹配人数四舍五入，`percentage = 1.0` 表示全部。
- 支持 `type`、`culture` 和 `religion` 筛选，未写的维度不限制。省略整个筛选时，省内所有可转换的 POP 都可被选中。建议写明筛选条件。目标可用 `to`，迁移的来源省还可用 `from`。原版 `move_pop = 612` 仍走游戏内置逻辑。
- 各指令只改变指定维度。优先并入同省、同职业、同文化和同宗教的现有群体，或由原版分配新 POP 编号。合并时使用接收组的群体属性。拆分时按人数分摊余额。整组转出后，暂停时可能短暂保留规模为 0 的记录，游戏运行后清理。
- 在国家事件里明确写出省份编号可影响其他国家的省。若只想处理本国人口，请同时写 `owns = 619` 等原版条件。

## 检查与排错

查看游戏目录的 `V2Extend.log`。解析失败会输出 `script:` 和被忽略的字段，运行期间按 `campaign:` 查找实际人数、军团和跳过原因。多条效果依次执行，不会在后续效果失败时自动撤销前面的变更。正式剧本请用新局或独立存档验证。插件移除后，已经写入存档的原版部队、人口、领土和战争不会自动撤销。
