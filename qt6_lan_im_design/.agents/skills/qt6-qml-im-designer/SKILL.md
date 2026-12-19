---
name: qt6-qml-im-designer
description: Design, implement, review, and refine polished Windows/Linux desktop instant-messaging interfaces using Qt 6, Qt Quick, and QML. Use for chat windows, conversation lists, message timelines, contacts, groups, file transfers, search, settings, themes, and desktop interaction. Do not use for mobile or web UI.
---

# Qt6/QML IM Designer

## Mission

Produce a cohesive, production-quality desktop IM interface for Windows and Linux. Follow the repository's `IM_DESIGN.md` as the source of truth. The product uses a Telegram-inspired desktop information architecture, balanced density, and complete Light/Dark themes, while maintaining its own visual identity.

## Mandatory context loading

Before changing UI:
1. Read the repository-root `IM_DESIGN.md`.
2. Read `docs/design/DESIGN_SYSTEM.md`.
3. Read `docs/design/COMPONENTS.md` when creating or changing shared components.
4. Read `docs/design/UI_ACCEPTANCE.md` before declaring work complete.
5. If a reference or implementation detail is unclear, consult `references/QML_IMPLEMENTATION.md`.

If a file is missing, do not silently invent a replacement design system. Report the missing source and use the constraints in this Skill conservatively.

## Non-negotiable constraints

- Target only Windows and Linux desktop.
- Use Qt 6 + Qt Quick/QML for UI.
- Do not create React, Vue, HTML, CSS, browser, WebView, mobile, or tablet UI.
- Use desktop three-column information architecture: navigation, conversation list, chat content.
- Default density is Balanced.
- Support Light and Dark themes equally.
- Use semantic Theme Tokens; do not scatter literal colors or dimensions through page files.
- Prefer reusable QML components over duplicated page-specific controls.
- Keep UI separate from network, persistence, and protocol logic.
- Do not claim a message is delivered/read unless the underlying state confirms it.
- Preserve keyboard, mouse, accessibility, high-DPI, and long-content behavior.
- Avoid decorative gradients, excessive blur, excessive shadows, neon colors, and card-heavy layouts.

## Design workflow

### Step 1 — Understand the task
Identify:
- Which page/component is affected.
- Which user action it supports.
- Relevant data and asynchronous states.
- Whether the change affects shared components or design tokens.
- Which platforms and window sizes need validation.

Do not redesign unrelated areas unless required for consistency.

### Step 2 — Plan before coding
Briefly state:
- Files to create/change.
- Components to reuse.
- Theme tokens needed.
- States to implement.
- Risks to existing behavior.

If the task is small and clear, proceed without asking unnecessary questions.

### Step 3 — Implement
- Use QML components and Qt Quick Controls 2.
- Prefer layouts (`RowLayout`, `ColumnLayout`, `GridLayout`) and anchors with clear ownership; avoid conflicting anchors.
- Use `ListView`/model-driven delegates for conversations and messages.
- Avoid creating one QML object per historical message outside a virtualized view.
- Keep delegates lightweight.
- Use `Theme` singleton for colors, spacing, typography, radii, and motion values.
- Use `Accessible.name`, `Accessible.description`, and appropriate roles where applicable.
- Provide hover, focus, pressed, selected, disabled, loading, empty, error, and offline states as relevant.
- Keep keyboard focus visible.
- Ensure IME composition is not interrupted by Enter-to-send behavior.
- Avoid blocking the GUI thread.
- Use platform abstractions for notifications, file dialogs, screen capture, and system tray behavior.

### Step 4 — Review both themes
For every UI change:
- Inspect Light theme.
- Inspect Dark theme.
- Check contrast for text, icons, borders, badges, and selected states.
- Check hover/focus/disabled states in both themes.
- Verify menus, dialogs, tooltips, scrollbars, and transient notifications also follow the theme.

A page is not complete if only one theme is polished.

### Step 5 — Validate desktop geometry
At minimum validate:
- 1280×800 default.
- 960×640 minimum.
- 100%, 150%, and 200% display scaling where available.
- Long Chinese names, mixed Chinese/English strings, long filenames, long URLs, empty avatars, and missing data.
- Window resize, maximize, restore, and multi-monitor movement where possible.

### Step 6 — Report
Summarize:
- Files changed.
- UI behavior added/changed.
- Theme coverage.
- Validation performed.
- Known limitations.
- Screenshots or test evidence if available.

Never say validation passed if it was not actually run.

## Component standards

Use or create shared components for:
- Avatar
- IconButton
- SearchField
- ChatListItem
- MessageBubble / MessageGroup
- MessageComposer
- StatusIndicator
- EmptyState
- TransferItem
- ContextMenu
- Dialog / Drawer

Do not create parallel variants with slightly different spacing or colors. Extend a shared component when the new behavior is generally reusable.

## Desktop interaction standards

- Icon-only controls need Tooltip and accessible name.
- Right-click menus should expose the same relevant actions as hover action bars.
- Escape closes transient overlays when safe.
- Tab order follows visual order.
- Enter sends and Shift+Enter inserts a newline by default, but IME composition must be respected.
- Avoid tiny targets; frequent controls should have 36–40 logical-pixel hit areas.
- Do not use mobile bottom navigation or phone-sized stacked layouts.

## Visual quality bar

The result should feel like a mature desktop messenger:
- clear separation between navigation, conversations, and active chat;
- restrained use of the accent color;
- readable message typography;
- consistent avatar and icon treatment;
- quiet but visible state indicators;
- clean empty/loading/error states;
- no accidental visual noise.

Use the values in `DESIGN_SYSTEM.md`; do not guess new values unless the design system is intentionally being revised.

## Definition of done

A UI task is done only when:
1. The intended workflow works.
2. Light and Dark themes are both checked.
3. Relevant states are covered.
4. Keyboard and mouse interactions are usable.
5. Desktop sizes and scaling are checked or limitations are stated.
6. Shared tokens/components are reused.
7. `UI_ACCEPTANCE.md` has been reviewed.
8. The final report distinguishes verified behavior from assumptions.
