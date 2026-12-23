# 超事件 UI · Modder 使用指南

## 快速开始

在自己 Mod 的 `interface/v2super.ini` 中定义样式。所有超事件继承 `[SuperEvent]`，命名样式只需要写与默认值不同的部分。

```ini
[SuperEvent]
Width=800
MediaHeight=468
Font=Microsoft YaHei
FontSize=22
TitleSize=28
Accent=C7AD77
CaptionShade=160

[Style.War]
TitleColor=FFD9AA
PanelColor=1D1110
BorderColor=9A5A42
CaptionAlign=right
CaptionPosition=bottom
CaptionBackground=120500
CaptionShade=178
ButtonColumns=2
ButtonBackground=44221D
HoverBackground=763C2B
```

在事件的最外层加两行，和 title、desc 同级。

```txt
Superevent = yes
SuperEventStyle = "War"
```

写 `SuperEventStyle = "War"` 时匹配 `[Style.War]`。省略样式名或拼错名称时使用 `[SuperEvent]`。省略 INI 时使用 DLL 内置样式。多个事件可以共用一个样式。事件图片、视频和配音仍分别由 SuperEventpicture、SuperEventVideo 和 SuperEventVoice 指定。

- 先试可选演示包中 interface/v2super.ini 的 Dispatch 和 Aurora。演示事件 998872 为双列按钮，998873 为叠加视频字幕。
- 建议使用 UTF-8 保存 INI，样式名用英文字母、数字或下划线。节名和键名不区分英文大小写。注释请另起一行，以 `;` 或 `#` 开头。
- **热重载**　超事件显示期间保存 INI，再按 F5。当前窗口会重新排版并读取贴图，音视频保持原有进度。事件脚本和本地化 CSV 在游戏加载时读取，更改后请重启游戏。
- **确定文件路径**　先找实际加载的事件文件所在 Mod 的 `interface/v2super.ini`，找不到才读游戏根目录的 `interface/v2super.ini`。两份 INI 不合并。若存在多个副本，请看游戏目录的 `V2Extend.log`，搜索最近的一条 `style=`，后面的 `ini=` 即实际尝试读取的位置。
- 这套 INI 由扩展绘制，和原版 Clausewitz 的 .gui 文件分开。普通事件继续使用原版界面。

## 只改变几个字的颜色

标题、正文、按钮里的文字可单独用 `§EC(R,G,B)` 指定颜色。用 `§!` 恢复当前样式的文字颜色。例如在 GBK 编码的本地化文件中写

```txt
V2E_NAME3;午夜的§EC(255,192,203)极光§!;;;;;;;;;;;;x
```

本地化各列使用分号分隔。建议用纯文本编辑器保存，避免表格软件把 RGB 参数中的逗号当成分列符，给整行添加双引号和额外逗号。不要用 UTF-8 覆盖原版 GBK 本地化文件。

## 参数表

长度和字号以设计像素计。窗口按屏幕可用空间整体缩小，按钮随之缩放。超出数值范围会限制到允许的范围。布尔值写 yes 或 no，颜色用六位 RRGGBB，例如 `C7AD77` 或 `#C7AD77`。透明度 0 表示完全透明，255 表示完全不透明。

### 面板和媒体

| 键名 | 内置值 | 含义 |
|---|---|---|
| Width | 800 | 面板宽度，480 至 1400 |
| MediaHeight | 510 | 图片或视频高度，240 至 820 |
| Margin | 10 | 媒体区左右边距和窗口内边距，0 至 60 |
| Spacing | 12 | 标题、媒体、按钮间距，0 至 48 |
| OffsetX / OffsetY | 0 / 0 | 相对屏幕中心的水平、垂直位移，正值向右、向下，窗口不会越出画面 |
| ScreenShade | 120 | 窗口背后游戏画面的黑色遮罩透明度 |
| PanelColor / BorderColor | 121416 / 726957 | 背景和边框颜色 |
| Accent | C7AD77 | 标题两旁装饰、滚动条和按钮悬停边框颜色 |
| Frame / Ornaments | yes / yes | 是否绘制内置边框、标题两侧菱形 |
| Font | Microsoft YaHei | 正文字体，也是标题和按钮的默认字体，需在玩家系统中可用 |

媒体区宽度为 Width 减去两倍 Margin，图片和视频会拉伸到这个矩形。比如 16:9 画面可以用 Width=980、Margin=10、MediaHeight=540。窗口总高度由各区和选项行数决定。

### 标题

| 键名 | 内置值 | 含义 |
|---|---|---|
| TitleFont / TitleSize | 跟随 Font / 28 | 字体与字号，16 至 44 |
| TitleWidth / TitleHeight | 自动 / 自动 | 默认宽度为面板的四分之三，高度为字号加 18。宽度写 0 恢复自动，高度最多为 100 |
| TitleAlign | center | left、center 或 right |
| OverlayTitle | no | 设为 yes 将标题叠在图片或视频上沿 |
| TitleBackground / TitleColor | 090B0D / F3ECDA | 标题栏和文字颜色 |

### 正文和字幕

| 键名 | 内置值 | 含义 |
|---|---|---|
| FontSize | 22 | 正文字号，14 至 36 |
| CaptionPosition | bottom | top、center、bottom 在媒体上叠加，below 在媒体下方单独留出正文区 |
| CaptionAlign | right | left、center 或 right |
| CaptionPadding | 24 | 正文和底色边缘的距离，4 至 64 |
| CaptionInset | 0 | 字幕条相对媒体区左右缩进，0 至 120 |
| CaptionMaxHeight | 媒体高度的三分之二 | 正文可见高度，超出时用滚轮翻阅。below 模式会预留这段高度，短句建议设为 72 至 110 |
| CaptionBackground / CaptionShade | 000000 / 158 | 字幕底色和透明度 |
| CaptionColor / TextShadow | F8F7F0 / yes | 正文颜色和黑色文字阴影。浅色底建议关闭阴影 |

### 选项按钮

| 键名 | 内置值 | 含义 |
|---|---|---|
| ButtonFont / ButtonSize | 跟随 Font / FontSize | 选项字体和字号，14 至 36 |
| ButtonAlign | center | left、center 或 right |
| ButtonColumns | 1 | 每行 1 至 3 个，从左到右再从上到下，末行居中 |
| ButtonGap | 6 | 按钮间距，0 至 32 |
| ButtonWidth / ButtonHeight | 自动 / 自动 | 宽度 0 表示自动，最小 80，最大受面板和列数限制。高度默认字号加 16，最大 88 |
| ButtonBackground / ButtonColor / ButtonBorder | 242629 / F4F0E6 / 736955 | 默认底色、文字、边框 |
| HoverBackground / HoverColor | 443C30 / FFE4A6 | 鼠标悬停时的底色与文字 |
| PressedBackground | 574328 | 按下时的底色 |

超过 12 个选项时使用游戏原生窗口。可以点击、按主键盘 1 至 9，或按 Esc 回到原版事件框。选择顺序与脚本中 option 的顺序一致。

### 使用自己的贴图

在对应样式下加入需要的字段。资源路径从 Mod 目录开始，找不到时再查游戏目录。建议使用带透明通道的 PNG，也支持 D3DX 能解码的 TGA、DDS 等。贴图会缩放到对应区域，所有文字由扩展另外绘制。

```ini
PanelImage=gfx/interface/super/panel.png
TitleImage=gfx/interface/super/title.png
ButtonImage=gfx/interface/super/button.png
HoverImage=gfx/interface/super/button_hover.png
PressedImage=gfx/interface/super/button_down.png
```

PanelImage 铺满窗口底层，事件图片或视频覆盖媒体区域。TitleImage 取代标题底色和内置标题框。按钮贴图按按下、悬停、普通状态依次回退，缺失时使用颜色绘制。要保留父样式中的其他参数并取消某张贴图，可在子样式写空值，如 `TitleImage=`。
