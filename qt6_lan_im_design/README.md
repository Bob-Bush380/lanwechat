# Qt6/QML 局域网 IM 设计规范包

本包面向 **Windows + Linux 桌面端** 局域网即时通信软件，采用 Telegram Desktop 的信息架构与交互效率作为参考，形成独立视觉系统。

## 文件结构

```text
qt6_lan_im_design/
├── IM_DESIGN.md
├── docs/design/
│   ├── DESIGN_SYSTEM.md
│   ├── COMPONENTS.md
│   └── UI_ACCEPTANCE.md
└── .agents/skills/qt6-qml-im-designer/
    ├── SKILL.md
    └── references/
        ├── QML_IMPLEMENTATION.md
        └── SCREEN_REVIEW_CHECKLIST.md
```

## 使用方法

1. 将 `IM_DESIGN.md` 放在项目根目录。
2. 将 `.agents/skills/qt6-qml-im-designer/` 放入项目的 `.agents/skills/` 目录。
3. 将 `docs/design/` 放入项目文档目录。
4. 在 Codex、Claude Code 或其他支持 Agent Skills 的开发代理中，要求其先读取 `IM_DESIGN.md`，并在涉及 UI 的任务中调用 `qt6-qml-im-designer` Skill。
5. 每次完成页面后，按 `UI_ACCEPTANCE.md` 和 `SCREEN_REVIEW_CHECKLIST.md` 验收。

## 设计原则

- 桌面优先，不设计移动端、响应式网页或 WebView UI。
- Qt 6 + Qt Quick/QML 为界面技术栈。
- Telegram 风格只作为交互和信息架构参考，不复制其商标、图标、插画或专有视觉资产。
- 浅色与深色主题同等维护。
- 默认平衡密度：信息紧凑但不拥挤。
- 所有尺寸、颜色、圆角、字体和动效通过 Design Tokens 管理。
