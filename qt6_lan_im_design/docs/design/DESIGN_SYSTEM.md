# DESIGN_SYSTEM.md
## Qt6/QML IM Design Tokens

本文件定义所有界面共用的语义 Token。具体色值可在视觉验收后微调，但组件必须引用语义名称，不得自行发明局部颜色。

## 1. 色彩

### 1.1 品牌与强调色

默认主题色为微信绿（参考截图的桌面微信配色）；可在设置中切换经典蓝、暮光紫、活力橙、玫瑰红，所有选中/激活态必须跟随 `accent`，不得写死绿色或使用中性灰表达选中。

| Token | Light（微信绿） | Dark（微信绿） | 用途 |
|---|---:|---:|---|
| `accent` | `#07C160` | `#0DA869` | 主要强调色、选中行/激活图标/勾选/开关/聚焦边框 |
| `accentHover` | `#06AD56` | `#16AB6E` | 强调色悬停/按下 |
| `accentSoft` | `#E6F7EE` | `#163D2C` | 选中项轻背景、菜单悬停、空态图标底板 |
| `accentText` | `#FFFFFF` | `#FFFFFF` | 强调色上的文字/图标（橙、蓝、紫、玫瑰等主题暗色下自动取深色） |
| `messageOutgoing` | `#95EC69` | `#0DA869` | 自己发送气泡 |
| `messageOutgoingText` | `#10261A` | `#062117` | 自己发送气泡文字 |
| `brandPanel` | `accent` 16% 混 `canvas`（淡雅主题色底） | `accent` 30% 混 `canvas`（深主题色底） | 登录页左侧品牌区，禁止纯白/纯黑 |
| `brandOn` / `brandMuted` | `textPrimary` / `textSecondary` | `#F3F8F5` / `#A7BFB4` | 品牌区标题/正文与辅助文字 |

### 1.2 Light 主题（参考桌面微信浅色）

| Token | 色值 | 用途 |
|---|---|---|
| `chrome` | `#E0E0E0` | 顶栏、导航栏 |
| `panel` | `#EEEEF0` | 会话/通讯录/设置分类栏 |
| `canvas` / `window` | `#FAFAFA` | 聊天、详情、文件、设置内容背景 |
| `surface` | `#FFFFFF` | 弹窗、卡片 |
| `surfaceAlt` | `#F2F2F4` | 次级填充、文件卡片 |
| `surfaceHover` | `#E4E4E6` | 悬停行 |
| `subtleBg` | `#F0F0F2` | 轻底色、幽灵按钮 |
| `border` | `#E0E0E2` | 细边框/分隔 |
| `searchFill` | `#FAFAFA` | 搜索框填充 |
| `searchBorder` | `#DDDDDD` | 搜索框边框 |
| `controlBorder` | `#D2D2D6` | 按钮/输入框/下拉框/对话框卡片外框（确保可点击位置可辨认） |
| `inputSurface` | `#F5F5F6` | 输入框填充 |
| `composerBg` | `#FAFAFA` | 输入悬浮容器 |
| `composerBorder` | `#E2E2E2` | 输入悬浮容器细边框 |
| `textPrimary` | `#19191A` | 主文字 |
| `textSecondary` | `#4C4C4D` | 次级文字 |
| `textTertiary` | `#9F9FA6` | 辅助文字、时间 |
| `icon` | `#656565` | 默认图标 |
| `messageIncoming` | `#FFFFFF` | 接收消息气泡 |
| `messageIncomingText` | `#19191A` | 接收消息文字 |

### 1.3 Dark 主题（参考桌面微信深色）

| Token | 色值 | 用途 |
|---|---|---|
| `chrome` | `#252526` | 顶栏、导航栏 |
| `panel` | `#2F2F30` | 会话/通讯录/设置分类栏 |
| `canvas` / `window` | `#1E1E1F` | 聊天、详情、文件、设置内容背景 |
| `surface` | `#2C2C2E` | 弹窗、卡片 |
| `surfaceAlt` | `#39393A` | 搜索框/输入框填充、文件卡片 |
| `surfaceHover` | `#3A3A3C` | 悬停行 |
| `subtleBg` | `#2A2A2B` | 轻底色、禁用按钮 |
| `border` | `#3E3E41` | 细边框/分隔 |
| `searchFill` | `#39393A` | 搜索框填充 |
| `searchBorder` | `#39393A` | 搜索框边框（同填充） |
| `controlBorder` | `#505055` | 按钮/输入框/下拉框/对话框卡片外框 |
| `inputSurface` | `#39393A` | 输入框填充 |
| `composerBg` | `#1E1E1F` | 输入悬浮容器（与画布同色） |
| `composerBorder` | `#2E2E30` | 输入悬浮容器细边框 |
| `textPrimary` | `#E1E1E5` | 主文字 |
| `textSecondary` | `#B0B0B5` | 次级文字 |
| `textTertiary` | `#7B7B80` | 辅助文字、时间 |
| `icon` | `#98989D` | 默认图标 |
| `messageIncoming` | `#2F2F30` | 接收消息气泡 |
| `messageIncomingText` | `#E1E1E5` | 接收消息文字 |

> 选中态规范：会话列表/通讯录选中行为整行实心 `accent` 背景 + `accentText` 文字（时间与预览为 `accentText` 约 78–82% 不透明度）；设置分类选中、筛选标签、分段控件选中为 `accent` 背景 + `accentText`；菜单/下拉选中项为 `accentSoft` + `accent` 文字与勾选图标；复选框、开关、输入聚焦边框、进度条、主按钮一律使用 `accent`。

### 1.4 状态色

| Token | Light | Dark | 使用 |
|---|---|---|---|
| `success` | `#2E9B62` | `#55C58A` | 在线、完成 |
| `warning` | `#C88724` | `#E5B45C` | 等待、注意 |
| `danger` | `#D94A4A` | `#F07171` | 失败、危险 |
| `info` | `#397FC2` | `#6CAFE8` | 信息提示 |
| `offline` | `#929BA5` | `#8795A3` | 离线 |

状态色必须搭配图标、文本或形状，不得仅靠颜色表达。

## 2. 尺寸与间距

采用 4 px 基础间距体系。

| Token | 值 | 用途 |
|---|---:|---|
| `space2` | 2 | 极小微调 |
| `space4` | 4 | 图标与文字微间距 |
| `space8` | 8 | 紧凑内部间距 |
| `space12` | 12 | 常规内部间距 |
| `space16` | 16 | 标准容器间距 |
| `space20` | 20 | 区块间距 |
| `space24` | 24 | 大区块间距 |
| `space32` | 32 | 页面级间距 |

## 3. 圆角

整体保持克制的小圆角（参考桌面微信的色块分层风格），不使用大圆角卡片与胶囊化容器；`radiusPill` 仅用于状态徽标与开关控件。

| Token | 值 | 用途 |
|---|---:|---|
| `radiusSmall` | 4 | 小徽标、引用缩略图、紧凑内嵌元素 |
| `radiusMedium` | 6 | 输入框内小控件、文件缩略图、分段控件、小标签 |
| `radiusLarge` | 8 | 消息气泡、搜索框、列表选中行、菜单、按钮 |
| `radiusXLarge` | 10 | 弹窗、设置卡片、文件行、输入悬浮容器、圆角窗口外框 |
| `radiusPill` | 999 | 状态徽标、开关控件、圆形图标按钮 |

## 4. 控件尺寸

| 控件 | 默认尺寸 |
|---|---|
| 顶部栏 | 36 px 高（仅窗口控制，无品牌文字） |
| 主导航栏 | 60 px 宽（仅图标，激活态用主题色） |
| 会话列表 | 280 px（240–360 px 可拖拽） |
| 会话列表行 | 66 px 高 |
| 聊天标题栏 | 48 px 高（单行标题，无头像） |
| 头像 | 42 px（聊天内 36 px，详情 84 px） |
| 搜索框 | 34 px 高，填充式圆角 8 |
| 常规按钮 | 34 px 高（登录主按钮 42 px） |
| 图标按钮 | 30–32 px |
| 输入区 | 悬浮圆角容器（圆角 10、1 px 细边框），内边距 10–12；可拖动上边缘调整高度（44 px 至画布约 60%，双击恢复自适应） |
| 进度条 | 4 px |

**头像规范**：统一为圆角方形（圆角约边长的 22%，`min 5 / max 24 px`），圆角由头像绘制本身裁剪，容器底色必须透明（`color: "transparent"`），避免选中行/彩色底上四角露出白色底块。未设置自定义头像时，按显示名做 FNV-1a 哈希，从 12 色明亮调色板（`#6C9BF5 #F2996E #5BC98C #9B8AFB #F486A8 #4FC3D0 #F2C14E #7C8CF8 #E88BBF #6FBF73 #E9856B #5DA9E9`）中确定性取色；首字母按底色亮度自动选择深色 `#1F2329` 或白色，禁止深暗、发灰的统一色。群头像按群 ID 取色并沿用同一亮色盘与自动字色。

## 5. 字体

默认字重：全局 **Medium (500)**，保证 Windows 中文正常笔画粗细，不再使用偏细的 Light/Normal 观感；正文、按钮、标签统一由 `theme.fontWeight` 驱动，避免局部回退到 `Font.Normal`。

字体大小：提供 4 档可调（`theme.setFontSize` / `theme.fontSizeChoices`，按 `QSettings` 键 `ui/fontSizeId` 持久化）：

| 档位 | 缩放 | 页面标题 | 会话标题 | 正文 | 次要 | 辅助 |
|---|---:|---:|---:|---:|---:|---:|
| 小 | 0.90 | 16 | 14 | 13 | 12 | 11 |
| 标准 | 1.00 | 18 | 16 | 14 | 13 | 12 |
| 大 | 1.12 | 20 | 18 | 16 | 15 | 13 |
| 特大 | 1.25 | 23 | 20 | 18 | 16 | 15 |

所有 QML 字号必须使用 `theme.font*` token（或基于 `theme.fontPageTitle` 的派生值），不得写死像素字号；登录页表单使用 `Flickable`，确保特大字号下不被裁切。

字体栈：
- Windows：`Microsoft YaHei UI, Microsoft YaHei, Segoe UI, Noto Sans CJK SC, Noto Sans, sans-serif`。
- Linux：Noto Sans / Noto Sans CJK SC / 系统 UI 字体。
- 中文、英文、数字混排需检查字重与基线一致性。

## 6. 动效

| 场景 | 时长 |
|---|---:|
| Hover / Press | 100–140 ms |
| Tooltip | 400–600 ms 延迟 |
| 淡入淡出 | 120–180 ms |
| 面板展开 | 180–240 ms |
| 页面切换 | 160–220 ms |

统一使用平滑 ease 曲线；不使用持续循环的装饰动画。

## 7. 阴影与边框

- 用色块分层区分区域：`chrome`（顶栏/导航栏）→ `panel`（会话/通讯录/设置分类栏）→ `canvas`（聊天/详情/文件/设置内容），不画面板分隔竖线。
- 搜索框沿用填充色（`searchFill`），输入框、下拉框、幽灵/危险按钮、禁用的发送按钮统一使用 1 px `controlBorder` 外框（悬停 ghost 用 `accent`、danger 用 `danger`），避免浅色/深色下点击位置无法辨认；聚焦时边框变 `accent`。
- 悬浮输入容器使用 `composerBg` + 1 px `composerBorder`；深色下背景与画布同色，仅靠细边框界定。输入区上边缘可拖动改高（双击复位），工具栏 Tooltip 显示在按钮**右侧**，靠近窗口右缘时自动改到**左侧**，禁止显示在下方被窗口底边裁切。
- 登录页左侧为 `brandPanel` 主题色混合底 + 两枚低透明度主题色装饰圆环，右侧为 `canvas` 底色；右侧表单区放 `Flickable` 以兼容大字号。绝不允许左右两栏都是纯白或纯黑。
- 弹窗/菜单使用 `DialogSurface`（圆角 10 / 菜单 8，亮/暗色均以 `controlBorder` 或 `border` 勾勒）；打印对话框的每个设置卡片与下拉/份数输入框都必须有 1 px 外框。列表行不加阴影，消息气泡无边框、无尾巴、无阴影。
- 圆角窗口外框在 Windows 上为 10 px 并带 1 px `windowBorder` 细线，Linux 保持直角。

## 8. QML 使用规则

建议提供 `Theme` 单例：

```qml
// 示例接口，仅作结构示意
Theme.window
Theme.surface
Theme.surfaceHover
Theme.textPrimary
Theme.textSecondary
Theme.accent
Theme.border
Theme.radiusMedium
Theme.spacing16
Theme.isDark
```

页面组件不得直接写 `"#3390EC"` 等颜色常量。颜色值只允许出现在主题定义文件中。
