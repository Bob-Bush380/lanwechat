# QML_IMPLEMENTATION.md
## Implementation guidance for Qt 6 desktop IM

This reference supplements the design Skill. It is not a replacement for Qt documentation.

## Suggested module structure

```text
src/
├── app/
│   ├── main.cpp
│   └── ApplicationController.*
├── ui/
│   ├── Main.qml
│   ├── theme/
│   ├── components/
│   ├── pages/
│   └── dialogs/
├── models/
│   ├── ConversationListModel.*
│   ├── MessageListModel.*
│   ├── ContactListModel.*
│   └── TransferListModel.*
├── services/
│   ├── ChatService.*
│   ├── ContactService.*
│   ├── TransferService.*
│   └── DiscoveryService.*
└── platform/
    ├── NotificationAdapter.*
    ├── FileDialogAdapter.*
    └── ScreenCaptureAdapter.*
```

## Theme implementation

Use a singleton or registered QML module for semantic tokens. Example conceptual API:

```qml
Theme.isDark
Theme.window
Theme.surface
Theme.surfaceAlt
Theme.surfaceHover
Theme.surfaceSelected
Theme.border
Theme.textPrimary
Theme.textSecondary
Theme.accent
Theme.success
Theme.warning
Theme.danger
Theme.spacing8
Theme.spacing16
Theme.radiusMedium
Theme.motionFast
```

Do not let individual pages calculate theme colors independently.

## Lists and performance

- Use `ListView` with stable model roles for conversation and message histories.
- Use paging or incremental history loading for large conversations.
- Avoid nested ListViews unless interaction requires them.
- Avoid expensive blur and multi-layer shadow effects in delegates.
- Avoid rebuilding all delegates on every unread count or presence update.
- Keep image decoding and file hashing off the GUI thread.
- Preserve scroll position when older messages are prepended.
- Only auto-scroll when the user is already near the bottom or explicitly requests latest messages.

## Keyboard and input method

- Enter-to-send must account for active input method composition.
- Shift+Enter inserts a line break.
- Ctrl+K and Ctrl+F should be handled at application/window scope without stealing text input unexpectedly.
- Focus should return to the composer after sending if that matches the user workflow.
- Test Chinese Pinyin composition, candidate selection, and multiline input on Windows and Linux.

## Platform-specific concerns

- Use Qt abstractions first.
- Keep OS-specific notification, tray, file chooser, and screen capture code behind adapters.
- Verify Wayland screen capture permission flow; do not assume X11 behavior applies.
- Verify window decoration and drag behavior under different Linux desktop environments.
- Use logical pixels and test high-DPI scaling.
