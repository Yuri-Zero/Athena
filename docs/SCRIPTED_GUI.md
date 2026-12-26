# Scripted GUI 自定义界面

适用于《维多利亚 2》3.04 汉化版和 Athena 的 **V2Extend 0.22.0**。你可以给玩家添加窗口、按钮、图片和可滚动的列表，按国家或游戏条件控制显示。按钮既可以改界面里的数字，也可以让游戏扣款、增加威望、设置国家标志或触发事件。

初次制作建议先试下面的 **F8 计数器**。它只改一个界面变量，不会扣钱。想先玩完整示例，可以直接看下一节。

**接口范围**　这套写法参考了[钢铁雄心 IV 的 Scripted GUI 教程](https://cooderatom.github.io/hoi4-zh-wiki/Scripted_GUI_modding.html)。窗口显示给本地玩家，AI 国家可执行 Modder 明确列入策略的按钮效果。原版脚本请使用《维多利亚 2》的条件与效果。钢铁雄心的国策、选中州等专用上下文仍不支持。联机同步尚未验证。

## 体验法国和俄国示例

把完整示例包解压到游戏根目录，让 `Play-ScriptedGUI.cmd` 和 `v2game.exe` 在同一层。双击 `Play-ScriptedGUI.cmd`，选择 1836 年的法国或俄国，进入地图后按 **F7** 或点击左下角的入口。若已有 `Athena.ini`，启动脚本会保留它，请确认其中启用了 Athena 和 `V2Extend.dll`。

| 开局国家 | 可以做什么 | 确认后的变化 |
| --- | --- | --- |
| 法国 `FRA` | 在陆军部添加 2 至 6 场演习，逐行撤回，超过 3 行可滚动 | 签发演习令扣除 £1,000，基础威望增加 2。两类科目都入选、排满 6 场各额外增加 1 |
| 俄国 `RUS` | 在铁道测绘委员会选择近、中、远三档勘测终点 | 分别扣除 £500、£1,000、£1,800，基础威望分别增加 1、2、4。拨款只用于勘测 |

两个方案各自只能批准一次。正威望收益会受游戏中的国家修正影响。示例的 [窗口布局](../scripted-gui-demo/mod/AthenaScriptedGUI/interface/sg_council.gui)、[条件与效果](../scripted-gui-demo/mod/AthenaScriptedGUI/common/scripted_guis/sg_council.txt)、[图片定义](../scripted-gui-demo/mod/AthenaScriptedGUI/interface/sg_council.gfx) 和 [中文文本](../scripted-gui-demo/mod/AthenaScriptedGUI/interface/scripted_guis/sg_council.csv) 可以对照阅读。

## 两个文件做出法国 F8 计数器

以下路径都从**正在加载的 Mod 目录**算起。用示例包练习时，起点就是 `mod/AthenaScriptedGUI/`。新建两个文件，保留原示例即可。Scripted GUI 的 `.gui`、`.gfx`、`.txt` 和 `.csv` 都用 **UTF-8** 保存。请检查文件扩展名，避免保存成 `.gui.txt`。

### 第一步　画窗口

新建 `interface/sg_training.gui`，完整复制这一段。

```txt
guiTypes = {
    containerWindowType = {
        name = fra_training_window
        title = "法国训练处"
        orientation = center
        size = { 380 220 }
        shortcut = F8
        closable = yes
        moveable = yes

        instantTextBoxType = {
            position = { 24 58 }
            size = { 332 32 }
            text = "本期训练  [?fra_points] / 3     国库 £[?money]"
        }
        progressBarType = {
            position = { 24 100 }
            size = { 332 12 }
            min = 0
            max = 3
            bind = fra_points
            color = E3BD76
        }
        buttonType = {
            name = train
            position = { 24 144 }
            size = { 332 44 }
            buttonText = "安排一次训练"
            pdx_tooltip = "增加 1 点训练进度，最多 3 点。"
        }
    }
}
```

### 第二步　让按钮生效

新建 `common/scripted_guis/sg_training.txt`，完整复制这一段。

```txt
scripted_gui = {
    fra_training = {
        window_name = fra_training_window
        context_type = player_context
        initially_visible = no
        potential = { tag = FRA }

        triggers = {
            train_click_enabled = {
                check_variable = { fra_points < 3 }
            }
        }
        effects = {
            train_click = {
                add_to_variable = { fra_points = 1 }
            }
        }
    }
}
```

### 第三步　启动并检查结果

通过 Athena 启动这个 Mod，选择法国并进入地图。按 **F8** 打开窗口，连点三次“安排一次训练”。数字会从 0 增到 3，进度条填满，按钮变灰。按 **Esc**、点右上角关闭按钮或再按 **F8** 都能关闭。重新打开仍有 3 点。

如果你在使用自己的 Mod，可在游戏目录运行下面的命令。将文件名换成实际的 `.mod` 文件名。

```bat
AthenaLauncher.exe -mod=mod/MyMod.mod
```

这里有三个名字需要分清。

| 名字 | 用途 |
| --- | --- |
| `fra_training` | 这组界面逻辑的唯一 ID，其他窗口可以引用它 |
| `fra_training_window` | 布局的 `name`，要和逻辑里的 `window_name` 完全一致 |
| `train` | 按钮的 `name`，决定了对应的 `train_click` 和 `train_click_enabled` |

名字区分大小写，可用英文字母、数字、下划线、点和短横线，最多 96 个字符。同一个窗口里的控件名不能重复。不同窗口可以各有一个 `train` 按钮。

## 在什么地方显示窗口

脚本使用 `player_context`，默认作用于当前本地玩家控制的国家。主菜单和选国界面没有这个上下文。地图上点选其他国家不会切换玩家国家。

| 逻辑字段 | 作用 |
| --- | --- |
| `potential = { tag = FRA }` | 只有玩家控制法国时才允许显示。删掉这一行即可供所有玩家国家使用 |
| `visible = { check_variable = { fra_open = 1 } }` | 用变量控制显示，适合让另一个按钮负责打开窗口 |
| `initially_visible = no` | 首次进入时先关着，默认值为 `yes`。适合用窗口快捷键打开 |
| `parent_window_token = decision_tab` | 只在原版政治界面的“决议”页打开时显示 |
| `parent_window_token = top_bar` | 使用游戏主界面，位置按屏幕计算。要靠近顶栏，可在布局里设 `orientation = top` 和向下的偏移 |
| `parent_window_name = fra_training` | 跟随另一个自定义窗口显示，位置相对父窗口计算 |

**让计数器跟随决议页**时，把 `fra_training` 里的 `initially_visible = no` 替换为以下两行。

```txt
initially_visible = yes
parent_window_token = decision_tab
```

按 **Ctrl+F5** 重读后，若之前已经手动关闭窗口，可在决议页按 F8 再打开。新开局时，进入“政治 → 决议”就能看到计数器，切换到其他标签或关闭政治界面时它会消失。这个选项只控制显示时机，窗口仍按屏幕定位，原版决议列表的排版保持不变。

如果父窗口里还有一个名为 `rail_panel` 的 `containerWindowType`，在子窗口中写 `parent_window_name = rail_panel_instance` 就能相对这个内层容器定位。内层容器的名字必须唯一，隐藏容器也会隐藏子窗口。不能将动态列表中的重复行设为父级。

`parent_window_name` 和 `parent_window_token` 只能选一个。子窗口的父级必须存在且可见，不能循环引用。窗口快捷键也受 `potential`、`visible` 和父级显示条件限制。

## 控件、按钮和键盘

布局文件放在 `interface/sg_*.gui` 或 `interface/scripted_guis/*.gui`。这些文件由 Athena 单独读取，请将需要交给原版读取的界面放在其他文件中。一个 `guiTypes` 可以有多个顶层窗口，每个窗口使用 `containerWindowType` 或 `windowType`。

| 元素 | 常用写法 |
| --- | --- |
| 窗口或内层容器 | `containerWindowType` 可以包住其他控件。内层控件的位置相对容器计算 |
| 文字 | `instantTextBoxType` 默认单行，`textBoxType` 默认换行。可设 `fontSize = 16`、`bold = yes`、`format = center` |
| 按钮 | `buttonType` 或 `guiButtonType`，用 `buttonText` 写标题，`pdx_tooltip` 写悬停提示 |
| 图片 | `iconType`，用 `spriteType` 指向图片定义，或用 `texturefile` 指向文件 |
| 进度条 | `progressBarType`，指定 `min`、`max` 和 `bind`，也可以用 `value` 设置固定值 |
| 动态网格 | `gridBoxType`，指定 `name`、`size` 和 `slotsize`，每一项按独立行模板生成 |

- `position = { 20 40 }` 向右偏移 20 像素、向下偏移 40 像素。也可以写成 `position = { x = 20 y = 40 }`。子控件的 `size = { 100%-40 32 }` 表示比父容器窄 40 像素、高 32 像素。
- `orientation` 控制对齐位置，常用值有 `upper_left`、`upper_right`、`lower_left`、`lower_right`、`center`。颜色可写成 `background = 19334F` 或 `color = { 255 245 220 }`。裸写的 `#` 会开始一行注释。
- 带 `title` 的窗口可以设置 `moveable = yes` 拖动标题栏，`closable = yes` 显示关闭按钮并支持 Esc。`modal = yes` 会拦住窗口外的鼠标点击，`dim = 132` 设置背景暗度。单独做小入口时可用 `transparent = yes` 让空白区域透过点击。
- `shortcut` 可用 A 至 Z 或 F1 至 F12，F5 保留给重读。窗口快捷键切换开关，按钮快捷键触发普通左键效果。避免让同时显示的控件共用一个键。

按钮 `train` 可以绑定下列动作。鼠标按下和松开要落在同一控件上。

| 写在 `triggers` 中 | 写在 `effects` 中 | 操作 |
| --- | --- | --- |
| `train_visible` | — | 控制是否显示 |
| `train_click_enabled` | `train_click` | 普通左键 |
| `train_right_click_enabled` | `train_right_click` | 右键 |
| `train_ctrl_shift_click_enabled` | `train_ctrl_shift_click` | 按住 Ctrl 和 Shift 点击 |

也可组合 `alt`、`ctrl`、`shift` 和 `right`。通用条件 `train_click_enabled` 优先于各组合键的专用条件。要让左右键分别检查不同条件，避免同时给它们设通用条件。

如果写了 `effects = { on_close = { ... } }`，关闭操作会执行这段效果。用变量控制开关时，在这里把变量改回隐藏值，例如示例中的 `set_variable = { fra_open = 0 }`。只用快捷键开关的窗口可以省略 `on_close`。

## 变量、判断和原版效果

界面变量按玩家国家保存，同一国家的不同窗口可以读写同一个变量。建议给变量、数组和国家标志加上 Mod 自己的前缀。未设置的变量按 0 读取，`has_variable = fra_points` 可区分“尚未设置”和“已经设为 0”。

| 示例 | 结果 |
| --- | --- |
| `set_variable = { fra_points = 2 }` | 直接设成 2 |
| `add_to_variable = { fra_points = 1 }` | 增加 1。对应的减、乘、除、取余指令是 `subtract_from_variable`、`multiply_variable`、`divide_variable`、`modulo_variable` |
| `clamp_variable = { var = fra_points min = 0 max = 3 }` | 把结果限制在 0 至 3 |
| `clear_variable = fra_points` | 删除变量 |
| `set_temp_variable = { needed = 3 }` | 定义当前计算使用的临时变量，不写入存档 |
| `check_variable = { fra_points >= needed }` | 比较两个值。也可用 `=`、`!=`、`<`、`<=`、`>` |

界面数值是整数，范围为 −1,000,000,000 至 1,000,000,000。整数除法舍去小数，除数不能为 0。条件里可以计算临时变量，持久变量的修改要放在效果里。内置的 `money`、`leaders`、`year`、`country_index` 分别表示当前作用域的国库整数部分、将领数、年份、国家编号。请给自己的变量另取名字。

多个并列条件默认需要全部成立。可以用 `AND`、`OR`、`NOT`、`NOR` 组合条件。效果分支使用 `if = { limit = { ... } ... }`，需要另一分支时把 `else = { ... }` 紧跟在 `if` 后面。

### 让按钮花费国库资金

若想让 F8 例子在训练达到 3 点后再领取一次奖励，可以在窗口里加一个名为 `approve` 的按钮。先把窗口高度增到 290，再把下面的按钮放在 `train` 后面。

```txt
buttonType = {
    name = approve
    position = { 24 212 }
    size = { 332 44 }
    buttonText = "批准训练经费"
    pdx_tooltip = "花费 £100，获得 1 点基础威望。"
}
```

把下面的条件加入原有 `triggers` 内。

```txt
approve_click_enabled = {
    check_variable = { fra_points >= 3 }
    check_variable = { money >= 100 }
    NOT = { has_country_flag = demo_fra_training_paid }
}
```

把下面的动作加入原有 `effects` 内。一个界面绑定只写一个 `triggers` 和一个 `effects`。

```txt
approve_click = {
    native = {
        money = -100
        prestige = 1
        set_country_flag = demo_fra_training_paid
    }
}
```

**完全退出游戏再启动**，让原版脚本解析器读取新条件和效果。批准后国家标志会让按钮停用。和普通界面变量不同，`money = -100` 会实际扣除玩家国库中的钱。

- `has_country_flag`、`government` 等原版国家条件可直接写在条件块中。`native = { ... }` 可以把多条原版条件或多条原版效果作为一组交给游戏。已有国家事件可用 `country_event = { id = 12345 days = 0 }` 触发，请换成自己 Mod 中存在的事件 ID。
- `native` 内可执行原版脚本和 Athena 事件指令。用 `gui:变量名` 读写本国的界面整数。数组和 `[?变量]` 文本替换留在外层。想根据变量发放不同奖励，可仿照法国示例用 `if` 选择不同的 `native` 块。
- 原版脚本会通过游戏读取的第一份含 `political_decisions` 的决议文件加载。Athena 在读取时临时附加隐藏决议，磁盘上的原文件保持不变。完全移除政治决议文件的 Mod 需要保留一个能被游戏读取的 `decisions/*.txt`，例如写一行 `political_decisions = { }`。
- 原版命令中的文字需要能转换为汉化版的 GBK。请检查指令拼写、国家作用域和事件 ID。原版解析器有时会跳过复杂块中的未知字段，已经执行的原版效果无法自动撤销。把资金和资格检查放在点击条件中。

## 动态列表

法国示例把每场演习存进数组 `projects`。步兵操演记作 1，参谋推演记作 2。下面是一个简化版本，展示如何把数组、网格和每行的按钮对应起来。

先在主窗口内部放一个网格。以下坐标适合示例里的 780 × 476 窗口。

```txt
gridBoxType = {
    name = project_grid
    position = { 406 111 }
    size = { 350 180 }
    slotsize = { 342 60 }
    max_slots = { 1 3 }
}
```

在同一个 `guiTypes` 下，与主窗口并列定义每一行的布局。

```txt
containerWindowType = {
    name = project_row
    size = { 342 54 }
    instantTextBoxType = {
        position = { 8 10 }
        size = { 220 32 }
        text = "下标 [?i]    科目编号 [?v]"
    }
    buttonType = {
        name = remove_project
        position = { 248 10 }
        size = { 86 32 }
        buttonText = "撤回"
    }
}
```

最后在主窗口的逻辑绑定中关联数组。下面沿用法国示例的两个添加按钮名，已有 `effects` 时把动作合并进去。

```txt
dynamic_lists = {
    project_grid = {
        array = projects
        entry_container = project_row
        index = i
        value = v
    }
}
effects = {
    add_infantry_click = { add_to_array = { projects = 1 } }
    add_staff_click = { add_to_array = { projects = 2 } }
    remove_project_click = {
        remove_from_array = { array = projects index = i }
    }
}
```

第一行的 `i` 是 0，`v` 是该行的值。按下标删除可以准确撤回点击的那一行，即使其他行的值相同。网格从左上角开始填充，超出可见行数后可以在网格上滚动鼠标滚轮。行模板里不能再嵌套动态网格。

| 写法 | 含义 |
| --- | --- |
| `projects^num`、`projects^0`、`projects^i` | 数组长度、首项、下标为 `i` 的项 |
| `is_in_array = { projects = 2 }` | 数组里是否至少有一项等于 2 |
| `set_array_element = { array = projects index = i value = 2 }` | 把已有行改为 2 |
| `add_to_array = { array = projects index = 0 value = 1 }` | 在最前面插入 1 |
| `clear_array = projects` | 删除整个数组 |

每个数组最多 4096 项。临时数组使用 `add_to_temp_array`、`remove_from_temp_array`、`set_temp_array_element` 和 `clear_temp_array`。读取时同名临时值优先。

### 在显示前筛选项目

如果只想列出步兵演习，可以让 `project_grid` 的 `array` 指向临时数组 `infantry`，在主窗口的 `triggers` 中加入下面的条件。每次刷新时先计算临时数组，网格和动态属性都可以读取结果。

```txt
project_grid_visible = {
    clear_temp_array = infantry
    all_of = {
        array = projects
        if = {
            limit = { check_variable = { v = 1 } }
            add_to_temp_array = { infantry = v }
        }
    }
    check_variable = { infantry^num > 0 }
}
```

`all_of` 遍历到第一条不满足的条件就停止。上例用 `if` 跳过其他科目，让循环继续。`any_of` 在第一次满足时停止。空数组的 `all_of` 成立，`any_of` 不成立。遍历默认使用 `v` 和 `i`，也可以用 `value` 和 `index` 改名。

筛选后，行号指向临时数组。若要从原数组中撤回选中项，可在筛选时把原下标 `i` 加入另一个临时数组 `original_indices`，撤回时使用 `remove_from_array = { array = projects index = original_indices^i }`。两份临时数组都要在遍历前清空。

**国家列表**可以用 `add_to_array = { partners = RUS }` 存入俄国的游戏内编号，再给对应的 `dynamic_lists` 条目加上 `change_scope = yes`。此时行内原版条件和效果会作用于这一行的国家，`[This.GetTag]` 显示行国家，`[ROOT.GetTag]` 显示玩家国家。界面变量仍归玩家国家。普通科目编号列表请保持默认的 `change_scope = no`。

## 图片、文字和动态属性

### 用 .gfx 定义图片

把图片放进 Mod，例如 `gfx/scripted_guis/manoeuvres.tga`。新建 `interface/sg_training.gfx`，或把定义放进 `interface/scripted_guis/*.gfx`。这段示例使用演示包已有的图片。

```txt
spriteTypes = {
    spriteType = {
        name = GFX_training_cards
        texturefile = "gfx/scripted_guis/manoeuvres.tga"
        noOfFrames = 2
    }
}
```

在布局中用 `iconType` 引用它。

```txt
iconType = {
    name = training_card
    position = { 8 6 }
    size = { 54 42 }
    spriteType = GFX_training_cards
    frame = 1
}
```

支持 PNG、DDS、BMP、JPG、JPEG 和 TGA。使用相对路径和正斜杠。图片按水平方向均分成 1 至 256 帧，`frame` 从 1 开始。上例中第 1 帧是图片左半边，第 2 帧是右半边。

如果把图片放在行模板中，可在主窗口逻辑里写 `properties = { training_card = { frame = v } }`，按行值显示不同图片。还可以动态设置控件的 `image`、`x`、`y`、`text`、`value` 和 `tooltip`。例如法国示例用 `exercise_meter = { value = projects^num }` 更新进度条。

### 中文文本与标签

可直接在 `.gui` 里写中文，也可以新建 `interface/scripted_guis/sg_training.csv`，每行写一个键和一段文字。用分号分隔两列，换行写成 `\n`。

```csv
SG_TRAIN_TITLE;法国训练处
SG_TRAIN_INFO;[GetDate]  ·  [GetTag]\n训练进度 [?fra_points] / 3
SG_TRAIN_READY;训练完成
SG_TRAIN_WAIT;训练进行中
```

在布局中写 `title = SG_TRAIN_TITLE` 或 `text = SG_TRAIN_INFO`。要显示多行，给文字框留足高度并使用 `textBoxType`。

| 标签 | 显示内容 |
| --- | --- |
| `[GetDate]`、`[?year]` | 游戏日期、年份 |
| `[GetTag]`、`[This.GetTag]`、`[ROOT.GetTag]` | 当前国家 TAG、当前国家 TAG、玩家国家 TAG |
| `[?money]`、`[?leaders]`、`[?country_index]` | 国库整数部分、将领数、国家编号 |
| `[?fra_points]`、`[?projects^num]` | 界面变量、数组长度 |
| `[!approve_click]`、`[!approve_click_enabled]` | 对应按钮的效果或条件摘要，适合写在提示中。部分命令会显示脚本原文 |

需要根据条件切换文字时，把下面的 `defined_text` 与 `scripted_gui` 并列写在逻辑文件顶层，然后在布局里使用 `text = "[TrainingStatus]"`。按顺序采用第一条满足条件的文本，最后一条用于兜底。

```txt
defined_text = {
    name = TrainingStatus
    text = {
        trigger = { check_variable = { fra_points >= 3 } }
        localization_key = SG_TRAIN_READY
    }
    text = { localization_key = SG_TRAIN_WAIT }
}
```

## 重读、存档和排错

- **Ctrl+F5** 会重读布局、图片、中文文本和界面逻辑，保留当前变量和已有窗口的开关状态。添加或修改原版条件、效果后请**完全退出游戏并重启**。仅退到主菜单或读档不能重新编译原版脚本。
- **存档**会按国家把持久变量、数组和 AI 上次成功选择的日期写进 `.v2` 的 `# athena_sgui_v1` 注释行。切换存档或重开剧本时会恢复对应记录。临时变量、临时数组、拖动位置、滚动位置和快捷键开关状态不保存。若用持久变量控制 `visible`，该变量会随存档恢复。
- **界面不刷新**时先检查是否写了 `dirty = revision`。它会复用上次生成的控件，直到 `revision` 的值发生变化。新手可以省略 `dirty`，特别是界面要实时显示国库、日期或原版条件时。
- **文件大小和布局限制**包括单个脚本文本文件最多 1 MiB，单个窗口最多 2048 × 1536 像素，静态布局最多 512 个控件。动态列表只生成可见行，建议先用小窗口、小列表验证。

遇到问题，可打开游戏根目录的 `V2Extend.log`，搜索 `scripted_gui:`。

| 现象或日志 | 检查方法 |
| --- | --- |
| 没有 `loaded` 记录 | 确认已通过 Athena 加载正确的 Mod，逻辑文件在 `common/scripted_guis/`，编码是 UTF-8 |
| `missing window` 或 `unknown element` | 对照 `window_name`、布局 `name` 和动作前缀，检查大小写 |
| `keeping previous layout` | 重读失败，仍在显示之前的界面。修正同一行日志里指出的文件或字段，再按 Ctrl+F5 |
| `native script unavailable or changed` | 原版脚本有改动，退出游戏再启动 |
| `native` 后出现 `missing` 或 `incomplete` | 查找 `native scripts attached` 记录，再检查原版条件、效果的拼写和作用域 |
| 能看到界面但点不动 | 确认有对应的 `_click` 动作、条件成立、控件启用，并检查是否被其他模态窗口挡住 |

## AI 按钮策略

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

**动态列表**　如 `pick_click = { grid = projects weight = var:priority }`。网格中每个合格行单独参与选择，可在行条件中读取该列表定义的索引和值变量。AI 不会替其他国家操作 `change_scope = yes` 的行。

在 `V2Extend.log` 中搜索 `scripted_gui: AI`，可看到启用的窗口数量和实际执行的国家、动作、日期编号及行号。静态按钮的 `row=-1`，列表行号从 0 开始。已验证 3.04 汉化版单机，未验证多人同步。
