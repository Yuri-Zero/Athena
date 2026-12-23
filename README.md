# 何为雅典娜

雅典娜平台是一个由鸽王尤里零借助AI开发出来的，旨在更好的服务维多利亚2MODDER而开发出来的拓展引擎。 其采用注入DLL的形式为维多利亚2增加了更多便于MOD制作的接口功能。

> 当前版本：V2Extend 0.15.0（2026-12-24），`change_country_name` 与 `change_tag_flag` 的当前覆盖可随存档保存，并在读档或重启游戏后恢复。0.15.0 的专项说明见 [README-0.15.0.md](README-0.15.0.md)。

安装方法：将 Athena.dll、Athena.ini、AthenaLauncher.exe 和 Athena 文件夹放入维多利亚2 3.04的游戏目录。

如何使用：

1.如果你是基于根目录开发的MOD：直接使用AthenaLauncher.exe启动游戏

2.如果你采用了.mod文件做了文件隔离：修改维多利亚2游戏根目录里的launcher/launcher.cfg，将“Start Victoria 2” 按钮里的 `"arg" = "v2game.exe"` 改为 `"arg" = "AthenaLauncher.exe"`。然后启动victoria2.exe，选择MOD后启动游戏即可。这是最简单的方法。

## 目录

- [超事件](#超事件)
- [超事件样式自定义](#超事件样式自定义)
- [按名称杀死将领](#按名称杀死将领)
- [火星兵(sub_unit)](#火星兵sub_unit)
- [custom_effect_tooltip和hidden_effect](#custom_effect_tooltip和hidden_effect)
- [自定义文本颜色](#自定义文本颜色)
- [按钮声音自定义](#按钮声音自定义)
- [自定义国家政体旗帜](#自定义国家政体旗帜)
- [指定执政党](#指定执政党)
- [在指定地区兴建工厂](#在指定地区兴建工厂)
- [动态地名](#动态地名)
- [运行时修改国名与国旗](#运行时修改国名与国旗)
- [构建与开发](#构建与开发)
- [版本记录](#版本记录)

## 详细介绍

### 超事件

在一些钢铁雄心4MOD中，高技术力的MODDER可以制作出超事件，类似于![image-20261222210201793](docs/images/readme/image-20261222210201793.png)

现在你在维多利亚2中也可以实现这个功能了。

只需要你在你编写的事件中使用

```
Superevent = yes
```

就可以指明这个事件为超事件。

如果你指定这个事件为超事件，你可以启用以下代码

    SuperEventStyle = #指定超事件样式(这个下一节会详解)
    SuperEventpicture = #指定超事件显示图片
    SuperEventVoice = #指定超事件播放音频
    SuperEventVidoe = #指定超事件播放视频

范例如下:

```
country_event = {
    id = 998873
    title = "V2E_NAME3"
    desc = "V2E_DESC3"
    is_triggered_only = yes
    Superevent = yes
    SuperEventStyle = "Aurora"
    SuperEventVoice = "media/bells.mp3"
    SuperEventVidoe = "media/sky.mp4"
    option = {
        name = "V2E_OPT3"
    }
}
```

![image-20261222211312091](docs/images/readme/image-20261222211312091.png)

### 超事件样式自定义

为了方便Modder能够快速编辑出想要的超事件样式，雅典娜平台开放了相关接口，并允许Modder进行自定义。你可以在你的MOD的interface文件夹，建立一个V2super.ini文件，对超事件样式进行编辑，详细见UI.md

### 按名称杀死将领

在原版中有一条废用代码叫做kill_leader，这实际上是一条HOI3的遗留代码，作用是你去填写一个将领id，其能够杀死这个id的将领。这是因为钢铁雄心3中所有将领都是提前写好的。并且可以专门指派ID。但是在维多利亚2中，将领ID变得不现实（招募新将领），将领ID只能在存档文件中查找，并且每一局都会有变化。导致这条代码被废弃了。 现在雅典娜提供了一条新的代码 Kill_leader_name = ，来让你能够通过名称来杀死对应的将领（现在你可以实现大清洗了）

```
option = {
    name = "EVTOPTA12345"
    Kill_leader_name = "Full Leader Name"
}
```

- 可以写在事件的 `immediate`、`option`、`random_list` 等效果块，也可以写在 `decisions` 决议的效果块；`common/on_actions.txt` 中的效果块也会被同样处理。
- 只会在触发国的将领名单中查找。同名将领有多个时，杀死名单里的第一个；再次触发可处理下一个。找不到对应将领时不做任何事，并在 `V2Extend.log` 记录 `kill_leader_name: skipped ...`。

### 火星兵(sub_unit)

在原版中有一个代码为sub_unit，它的样式是

```
sub_unit = { 
	type = [unit type] 
	value = [province]
}
```

它的作用是允许玩家在省份得到一队指定类型的陆军单位。但是在原版中它只会生成一个规模巨大，补给为0，无法移动的幽灵部队。现在我们修复了这个问题，并且提供了一个新的标签允许你自定义这支部队的人数。

如

```
sub_unit = {
type = infantry
value = current ##这里的上级层是首都
unit_value = 1500
}
```

得到一支1500人规模的步兵。

### custom_effect_tooltip和hidden_effect

在钢铁雄心4中有一条代码为custom_effect_tooltip，也就是自定义提示框文本，这为MODDER提供了极大的便利。你可以随便制作出一些极具风格的文本内容来作为提示。现在你可以在维多利亚2中也这么搞了。 

只需要

```
custom_effect_tooltip = "V2E_TOPT1"
```

你就可以得到

![image-20261222213712212](docs/images/readme/image-20261222213712212.png)

当然，与此同时也搭配了**hidden_effect**，你现在可以实现隐藏效果了。

只需要

```
  hidden_effect = {
            capital_scope = {
                sub_unit = {
                    type = infantry
                    value = current
                    unit_value = 1234
                }
            }

```

你就可以得到一支1234规模的步兵，但是它不会显示在提示中。

### 自定义文本颜色

在原版中，你可以使用诸如§Y §G §R §W等字符，配合§!作为结束符，来达到将文本颜色定义为黄色 绿色 红色 白色的实现，我们拓展了这个功能。 使得它可以通过自定义RGB颜色来渲染文本。(注意字符集)

只需要在csv文本中使用

```
§EC(R,G,B) 文本§!
```

你就可以得到![image-20261222214306076](docs/images/readme/image-20261222214306076.png)

![image-20261222214326037](docs/images/readme/image-20261222214326037.png)

### 按钮声音自定义

你现在可以在事件中添加

```
EventOptionvoice = "media/chime.mp3"
```

来指定该选项按下后的声音。

### 自定义国家政体旗帜

在原版中，一个政体应用哪个后缀的国旗是由governments.txt中的flag_type=定死的。如果你新增政体，并且想给这个政体应用一批新的旗帜，你就必须修改flag_type=。但这也会带来一个很严重的问题：如果有新的flag_type，那渲染国旗文件的时候就会检查是否所有国家都有对应旗帜。如果没有，则会报错。

如你新增了一个名叫test的政体，你希望这个政体使用后缀名为test的国旗后缀。

如：

```
test = {
	liberal = yes
	conservative = yes
	reactionary = yes
	
	election = no
	appoint_ruling_party = yes
	flagType = test
}
 
```

那你就要在gfx/flags中为所有已存在国家都制作一面名为XXX_test.tag的国旗。否则游戏会报错。

可是实际上大部分情况下，新增的政体只会有极少数国家应用。而为此大动干戈实在是得不偿失。于是许多Modder便会只应用原版就有的flagType了事。

现在这个问题被解决了。你可以为单独国家指定单独政体应用的国旗。你只需要在common/countires文件夹，找到对应的国家，加入以下代码

```
government_flag = {
    government_type = government_type
    flag_file = flagfile
}
```

如在Russia.txt:

```
government_flag = {
    government_type = absolute_monarchy
    flag_file = FRA
}
```

这段代码便指定俄国在绝对君主制下，应用法国的国旗，而不是采用绝对君主制对应的flag_type，一个国家可以写多条不同政体的government_flag

对于flag_file的写法，支持以下写法：

```
flag_file = "RUS_special.tga"
```

```
flag_file = "gfx/flags/RUS_special.tga"
```

```
flag_file = "special/RUS_special.tga"
```

```
flag_file = RUS_special
```

**需要注意**：这个功能的优先级高于history文件中的

```
govt_flag = {
	c = hms_government
	flag = presidential_dictatorship
}
```

当两者并存时，会优先采用自定义旗帜。

且，你仍需准备 governments.txt中已经存在的flag_type的对应后缀国旗，以及一个原生国旗。（因为这个功能本身存在的意义是为了更好的实现那些特定国家拥有的特定政体观感，本身就不应该大范围应用到每一个国家）【也就是说你自己不增加flag_type的情况下，你仍需要准备XXX.tga XXX_monarchy.tga XXX_communist.tga XXX_republic.tga四个文件，放在gfx/flags里。除非你自己乐意**事倍功半，多此一举**，删除掉governments.txt里所有flag_type声明，并为所有国家添加自定义国家政体旗帜声明（实测可行）。】

### 指定执政党

在原版中有一条代码为**ruling_party_ideology**，但是这条代码在面对如果同时具有多个同一意识形态的党派，并不能很好的指定玩家真正想要的党派。现在我们增加了一条代码**ruling_party_name**，这条代码可以通过键值指定对应执政党。同时它也可以作为条件代码来使用。效果为判断执政党名是否为XXX

范例：

```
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

```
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

### 在指定地区兴建工厂

在原版中有一条代码是build_factory_in_capital_state =，该代码可以实现在首都所在地区得到一个指定类型的工厂/地区建筑，或为已存在的建筑升级。所以如果Modder想制作出在指定地区兴建工厂的效果，需要先迁都，之后用这条代码实现修建工厂，再把首都迁回来。现在我们实现了build_factory_in_state，你可以自由的为你想要的地区兴建工厂了！

```
country_event = {
    id = 990100
    ...
    immediate = {
        #在奥地利波希米亚州（AUS_625）开始兴建一座玻璃厂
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

`state` 也可以写该州内任意省份的数字 ID：

```
AUS = {
    build_factory_in_state = {
        factory_type = glass_factory
        state = 625
    }
}
```

- `factory_type` 填 `common/buildings.txt` 中的建筑键：

  - **工厂**（`type = factory`）：`fabric_factory`、`cement_factory`、`glass_factory`、`steel_factory`、`lumber_mill`、`canned_food_factory`、`small_arms_factory`、`clipper_shipyard` 等，共 30 个。
  - **省建筑**：`fort`、`naval_base`、`railroad`（0.12.0 新增）。未知键按无效处理：不执行且记录 `unknown building` 日志。

- `state` 有两种写法，对工厂与省建筑的含义略有不同：

  - **州区域键**：`map/region.txt` 中的键，例如 `AUS_619`（奥地利，首都维也纳）、`AUS_625`（波希米亚）、`AUS_641`（中匈牙利）、`BEL_387`（佛兰德）、`BEL_394`（瓦隆）。分裂归属的州会按当前国家作用域选择属于该国的州（例如 `BEL_394` 在 `BEL = { ... }` 中对应比利时部分，在 `LUX = { ... }` 中对应卢森堡部分）。
  - **省份数字 ID**：**数字表示省份 ID，不是州键的数字后缀**：例如 `state = AUS_613` 选的是 `AUS_613` 州（首府 616/Graz），而 `state = 613` 选的是省份 613（Salzburg）所属的 `AUS_612` 州。请勿把州键后缀直接当省份 ID 使用。
  - 目标是**工厂**时，数字省份仅用于定位所属州，工厂建在整个州。
  - 目标是**省建筑**时：数字省份表示**精确目标省**（如 `state = 620` 就是在 620 省建/升级）；区域键下，`fort`/`railroad` 默认作用于该州首府省（`state+0x268`，若首府非本国所有则退回州内首个本国省），`naval_base` 优先尝试首府省，若首府不是港口或不可建，则按州内省列表选择第一个“属于当前国家且有港口且可建”的省；不会默认建造到全州所有省。

- 目标州/省必须存在并**属于当前国家作用域**：状态对象与目标省都必须属于当前国家；他国州、他国省、无主州、无主省、未知键或越界省份会按无效处理：不执行且记录日志。要在他国建造，请用国家作用域让当前国家变成该国，例如 `BEL = { build_factory_in_state = { ... state = BEL_387 } }`。

- **工厂**沿用 0.11.0 行为：

  - 与 `build_factory_in_capital_state` 一样只是**开始施工**：目标州立刻增加一个在建工厂（州建筑数 +1、等级 0），按建筑正常工期完成后投产；走游戏资金/成本计算；重复调用会追加新的在建工厂，不会自动合并升级。
  - 沿用原版门槛：文明国家需要科技已解锁（如 1836 年奥地利对 `steamer_shipyard` 不建厂并记录未解锁；`fabric_factory` 等已解锁工厂可建）；未文明国家跳过科技门槛。不检查“已有同型工厂”“州内 8 个建筑上限”“是否殖民州”等原版触发条件；需要时请在脚本条件中自行判断。

- **省建筑 `fort` / `naval_base` / `railroad`** 采用原版省建筑效果（`build_fort_in_capital` / `build_railway_in_capital`）的路径：

  - 不是工厂施工：调用成功后**立即把目标省该建筑等级提高 1 级**（等级上限为建筑 `max_level`，原版为 6），**不扣资金、不进入施工队列、无工期**。这是原版两个省建筑效果的即时生效语义；`naval_base` 走同一套省建筑资格/等级 helper，原版没有对应的 `build_naval_base_in_capital` 关键字。

  - 沿用原版省建筑资格检查：目标省属于当前国家；文明国家需要建筑科技已解锁；受当前科技等级上限与建筑 `max_level` 限制；`naval_base` 需要目标省有港口（`port`）；`naval_base` 有 `one_per_state`（同州其他省已有/在建时拒绝；同省已有可升级）；`railroad` 的 `pop_build_factory` 文明限制在本效果中跳过（否则原版效果链会拒绝文明国铁路）。未文明国家按原版跳过科技/等级上限门槛。

  - 1836 年开局，奥地利与比利时已解锁 fort/naval_base，比利时已解锁 railroad，奥地利尚无 `experimental_railroad`；且科技等级上限均为 1（AUS 铁路为 0）。因此 1836 年新建到 1 级可成功，**同一建筑第二次升级会因科技等级上限被拒绝**；研究对应的 `max_fort`/`max_naval_base`/`max_railroad` 科技后才能继续升级。奥地利铁路在 1836 年不会建造并记录未解锁日志；比利时铁路可以建。以上是原版科技门槛，不是需要额外打开的新开关。

### 动态地名

在EU4中，不同文化的国家占领不同省份时，会根据国家的主流文化对地名进行动态变更。现在你在V2中也可以这么做了。

只需要新建一个csv文件，并按照文化名_省份代码或者文化名\_地区代码的格式进行编写。就可以指定主流文化为该文化的国家，占领该地块后应有的名字。

原生 `change_province_name` 在动态键有效时会被动态名覆盖；回退时恢复原生名。

省看省 owner，州看 state owner；只认 **primary culture**，accepted 不触发，controller/占领不改名。

REB、无主、`noculture`、缺键、空值、`*`、空白 → 回退原版。

#### 键格式与编写规则

- **省份键**：`<文化内部键>_<数字省份ID>`，例如 `czech_625`、`south_german_619`。
- **地区/州键**：`<文化内部键>_<regionKey>`，例如 `czech_AUS_625`、`wallonian_BEL_394`、`north_german_BEL_394`。这里的 `AUS_625`、`BEL_394` 是 `map/region.txt` 中的地区键，不是数字地区索引。
- **文化键**必须是 `common/cultures.txt` 里的内部键，例如 `south_german`、`north_german`、`wallonian`、`czech`、`polish`；不是本地化显示名（如“捷克”），也不是文化组名（如 `germanic`）。键区分大小写。
- 在 Mod 的 `localisation/` 目录下新建一个会被游戏加载的 `*.csv`（建议用独立文件名，如 `zz_dynamic_names.csv`），按原版 CSV 的 GBK/CP936 编码和分号列格式写入。**每个 CSV 的第一行会被游戏加载器忽略**，所以第一行请写成表头/注释，真实键从第二行开始：

```csv
#dynamic_names;English;French;German;;Spanish;;;;;;;;x
czech_625;【捷克】布拉格;;;;;;;;;;;;x
czech_AUS_625;【捷克】波希米亚;;;;;;;;;;;;x
wallonian_BEL_394;【瓦隆】瓦隆;;;;;;;;;;;;x
north_german_BEL_394;【北德】瓦隆;;;;;;;;;;;;x
```

如果直接把 `czech_625` 写在文件第一行，这个键会静默失效。

#### 显示与刷新

- 动态键存在时，**整段替换**该省/地区名。分裂地区（如 `BEL_394` 同时有 BEL、LUX 的省份，`AUS_702` 有 AUS、KRA 的省份）按各州的实际归属国（state owner）的主体文化分别取名，**不再保留**原版“国名 + 空格”前缀。`$REGIONNAME$` 等没有独立 state owner 的路径以地区首省所属州的主体文化近似。
- 地图省名标签在进入地图约 1.5 秒后开始检查，每 500 毫秒更新一次有变化的标签，并保留标签原有的坐标、角度和缩放。缩放、平移或重建标签后也会重新应用动态名。
- 自 V2Extend 0.13.1 起不再把动态名写入省份模板。没有动态键、值为空或主体文化不匹配时显示原生省名/模板名；玩家或脚本通过 `change_province_name`、`change_region_name` 设置的名字在动态键失效后会重新显示。
- 当前只覆盖 `$PROVINCENAME$`、`$STATE$`/`$STATENAME$`、`$REGIONNAME$`、省/州面板和地图省名等名称显示。极少数只走 region-only getter 的州 tooltip 可能按地区首省所属州的主体文化显示，而不是 state owner。
- 本汉化版的地图字体缺少 `【】`，地图上的动态省名会把它们显示为 `[]`；其他面板和事件仍按 CSV 原文显示。

### 运行时修改国名与国旗

V2Extend 0.14.0 新增两个通用效果：`change_country_name`（修改国名）和 `change_tag_flag`（修改国旗）。它们作用于当前国家作用域，在事件或决议执行时修改本局游戏内的显示，并在事件窗口/选项提示中生成可见的说明文字。从 V2Extend 0.15.0 起，保存游戏时会把仍生效的覆盖写入 `.v2` 存档，读档或重启游戏后恢复。

#### 修改国名：change_country_name

```txt
country_event = {
    id = 990100
    ...
    immediate = {
        AUS = {
            change_country_name = "奥地利帝国"
        }
    }
    option = { name = "MY_OPTION" }
}
```

- 参数是**字面文本**，不是本地化键：写 `change_country_name = "中华帝国"` 就会显示中文国名，不需要新建本地化 CSV。文本包含空格或中文时请使用英文双引号；引号只是脚本分隔符，不属于国名。
- 作用于当前国家作用域。可以用 `AUS = { ... }` 指定奥地利、`RUS = { ... }` 指定俄罗斯；不要写进 `history/countries`，事件、决议和 `on_actions` 的效果块中可以使用。
- `change_country_name = ""` 清除该国的运行时覆盖，恢复原版按当前政体旗型查表得到的默认国名。国名文本不会裁剪首尾空格，只有空字符串 `""` 才表示恢复；纯空格不会被当作空值。
- 效果会在事件窗口/选项提示中显示一行说明：`XX变更国名为: 新文本`。`XX` 是修改前的当前国名，例如 `俄罗斯帝国变更国名为: Test Country`；如果上一事件已经把国名改成 `Test Country`，下一事件会显示 `Test Country变更国名为: 中华帝国`。使用 `""` 恢复时显示 `XX恢复默认国名`。
- 推荐事件脚本使用 UTF-8 保存。合法 UTF-8 会被转换成游戏显示需要的 CP936；中文国名已在实机验证。极少数 CP936 字节对同时也符合 UTF-8 编码，可能被按 UTF-8 解释，因此非 ASCII 文本建议统一用 UTF-8 编写。
- 误写成 `change_country_name = { ... }` 时该效果不会执行；插件会完整跳过这个块，后续同级效果继续执行。
- 这是运行时国名显示，不是本地化修改：`$COUNTRY_ADJ$`（国名形容词）和少数直接读取旧国名格式器的界面仍保持原版。

#### 修改国旗：change_tag_flag

```txt
AUS = {
    change_tag_flag = "AUS_empire.tga"
}
```

- 参数是图片文件路径。路径规则与 `government_flag` 一致：可以直接写 `gfx/flags/` 下的文件名或相对路径（如 `AUS_empire.tga`、`special/AUS.png`），也可以写以 `gfx/` 开头的路径；没有扩展名时自动补 `.tga`。支持 `.tga`、`.png`、`.dds`、`.bmp`。
- 图片会先在当前 Mod 根目录查找，再查找游戏根目录。相对路径不允许包含 `..`、盘符、绝对路径或 UNC 路径。建议使用 93×64 的 TGA；图像会按格缩放绘入该国的国旗格。
- **运行时覆盖优先于静态的 `government_flag`。** `change_tag_flag = ""`（或裁剪后为空的纯空白）会清除覆盖，回退到当前政体的 `government_flag` 规则或原版旗帜；只要覆盖还在，更换政体时仍显示这面运行时国旗。
- 文件不存在、路径非法或图片损坏时，本次执行失败并记录日志，不会崩溃，也不会替换掉旧的有效旗帜。
- 效果会在事件窗口/选项提示中显示一行说明：`XX变更国旗`；使用 `""` 恢复时显示 `XX恢复默认国旗`。说明行不显示文件名。
- 误写成 `change_tag_flag = { ... }` 时该效果不会执行，块会完整跳过，后续同级效果继续执行。

#### 同时修改国名与国旗

在同一个 `AUS = { ... }` 中依次写入两个效果即可；执行顺序与书写顺序一致，事件窗口中会显示两行说明：

```txt
AUS = {
    change_country_name = "奥地利帝国"
    change_tag_flag = "AUS_empire.tga"
}
```

例如原国名为“中华帝国”时，实机显示为：

```text
中华帝国变更国名为: Athena QA Realm
中华帝国变更国旗
```

![修改国名后的效果说明](docs/images/readme/change-country-name-description.png)

![同一事件同时修改国名和国旗的两行说明](docs/images/readme/change-country-name-and-flag.png)

其他注意事项：

- **从 V2Extend 0.14.0 起提供这两个效果；把当前覆盖写入存档并在读档/重启后恢复需要 V2Extend 0.15.0 或更高版本。** 未安装插件时原版不认识这两个关键字，需要兼容未安装插件的环境时请把使用它们的事件/决议做成可选内容。
- **从 V2Extend 0.15.0 起，覆盖随存档保存。** 保存游戏后，插件会在 `.v2` 文本存档末尾追加一个独立的 `athena_v2extend_country_customization` 顶层块，按国家 TAG 记录国名与国旗路径（十六进制文本）；读档或重启游戏后，在进入地图刷新前恢复对应国家的国名和国旗。覆盖仍不修改磁盘脚本、原版图片或本地化文件。
- 保存时当前仍生效的覆盖会被写入本次存档：改名/换旗后保存，读回该档仍显示修改后的国名和国旗。可以同时保存多个国家的覆盖，或只保存国名/国旗中的一项。
- 用 `""` 恢复默认后，相应条目会在下一次保存时移除；没有任何覆盖时也不会再向存档写入本块。读一个没有该块的老存档不会恢复任何覆盖。
- 存档块只按国家 TAG 保存名字文本和原始旗图参数；读档时会重新查找图片。读档时如果旗图已被移动、删除、损坏，或所需 Mod 已不再加载，该国国旗恢复失败并记录 `save_persistence:` 日志，不会影响存档读取或国名恢复。
- 0.14.0 或未安装 V2Extend 的进程不会识别持久化块：存档仍能读，但不会恢复这些覆盖；用 0.14.0 载入并重新保存会覆盖掉旧块。要保留存档中的覆盖请使用 0.15.0。未知顶层字段不影响原版载入已在隔离 QA 副本验证。
- 可以继续使用 `custom_effect_tooltip = 本地化键` 为事件补充额外提示；新效果本身已自带上面的一行说明，不需要再为它们编写本地化键。
- 本页的两张截图取自隔离 QA 副本的实机运行；完整实现、日志与已知限制记录在本地发布文档中（不随源码仓库发布）。

## 构建与开发

- 使用 Visual Studio 的 C++ x86 构建工具，在仓库根目录运行 `build.cmd`。脚本会编译加载器、示例插件、V2Extend 和启动器，产物输出到 `dist/`，并运行 `tests/test.cpp` 的单元测试。
- 另行运行 `tests/flags.cmd` 可执行 `tests/flags.cpp` 的国旗图层布局与 D3D9 像素测试（需要 `build/qa` 下的测试资源）。该测试覆盖静态 `government_flag` 图层、动态层索引和运行时国旗所用的 D3D 表面。
- 主要源码：`src/country_customization.cpp` 负责 `change_country_name` / `change_tag_flag` 的效果、说明与国名查表 hook；`src/government_flags.cpp` 负责国旗图层与动态覆盖；`src/dynamic_names.cpp` 负责按文化查询动态地名；`src/build_factory_state.cpp` 负责指定地区建厂；`src/ruling_party.cpp` 负责执政党与效果工厂分发。
- `dist/Athena/plugins/V2Extend.dll` 是插件本体；`Athena-1.0.zip` 是包含加载器与 V2Extend 的发布包。

## 版本记录

- **V2Extend 0.15.0**（2026-12-24）：`change_country_name` / `change_tag_flag` 的当前覆盖随 `.v2` 存档保存，按国家 TAG 在读档/重启后恢复；保留没有覆盖时的原版读取与旧存档兼容。
- **V2Extend 0.14.0**（2026-12-24）：新增 `change_country_name`、`change_tag_flag` 及事件窗口中的可见说明文字；补充国名/国旗运行时覆盖在重新进入地图时的清理。
- **V2Extend 0.13.1**（2026-12-23）：动态省名/地区名的地图标签刷新，保留标签坐标、角度和缩放；不再写入省份模板。
- **V2Extend 0.13.0**：按归属者主体文化自动切换动态省名、地区名。
- **V2Extend 0.12.0**：`build_factory_in_state` 支持 `fort` / `naval_base` / `railroad`。
- **V2Extend 0.11.0**：新增 `build_factory_in_state`，可在指定州兴建工厂。
- **V2Extend 0.10.0**：新增 `ruling_party_name` 执政党效果与条件。
- **V2Extend 0.9.0**：新增按国家、政体定制国旗的 `government_flag`。
- **V2Extend 0.8.0**：新增 `custom_effect_tooltip` 与 `hidden_effect`。
