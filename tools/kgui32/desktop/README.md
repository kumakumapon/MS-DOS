# Desktop implementation

The ! counter in the top bar opens the latest 12 notifications for this
session. Ctrl+Shift+K then N opens the same list. A dot marks an unread
entry. Tap the row or press Enter to mark it read. Use Delete or D to
remove the selected entry. Closing a toast does not clear its history.
See [application registration](../APP-REGISTRY.md) for Kuma → Manage.

The PM32 desktop owns the session, drawing and event state in `desktop.c`.
Private implementation files are included in one translation unit so the
freestanding desktop keeps its static state private. There is no new guest
ABI. The registry, history, launcher geometry and compositor geometry compile as
separate objects. The drawing adapters still share one translation unit.

| Source | Responsibility |
| --- | --- |
| windows.inc, input.inc | Child lifetime, frame requests, pointer capture, keyboard and gesture dispatch |
| frames.inc | Root and child window decorations and paint order |
| compositor.inc | Layer collection, occlusion, wallpaper, dirty strips and presentation |
| shell.inc, notices.inc | Bars, status, shell pages and notifications |
| ../center.c | Unread counts, session history, pin and file association settings |
| commands.inc | Launch, recent items, pins, session actions and focus |
| builtins.inc | Welcome, launcher, shortcuts and System monitor |
| geometry.c, policy.h | Child placement, visible fragments, selection and formatting |
| launcher.c | Welcome layout and keyboard action slots |
| ../registry.c | Catalog validation and application and document lookup |
| ../history.c | Recent items, pins, validation and restoration |
| ../shell-ui.c | Page navigation, search and handler selection |

Run `make -C tools/kgui32 all test` from the repository root. The translation
generator scans the private includes, and the stack budget check reads the
post-LTO reports. Keep changes to hit testing paired with scene tests and
check both video modes using the webnp2 desktop and menu suites.
