# Desktop implementation

The ! counter next to the status display opens the latest 12 notifications for this
session. Ctrl+Shift+K then N opens the same list. A dot marks an unread
entry. Tap the row or press Enter to mark it read. Use Delete or D to
remove the selected entry. Closing a toast does not clear its history.
See [application registration](../APP-REGISTRY.md) for Kuma → Manage.

### Taskbar and desktop shortcuts

Settings can swap the taskbar and command strip and increase the taskbar
height from 32 to 40 pixels. The larger buttons use the existing window
margin. Hit testing, repaint bounds, tray and long presses use the same
bar geometry. KGUIPREF.DAT v4 appends one little-endian word at offset 48
with bit 0 for top placement and bit 1 for taller buttons. Defaults still
write v3. Readers also accept v1 and v2.

The first column of the desktop shows six pinned applications on PEGC or
ten on Cirrus, in catalog order. A window covering a shortcut receives
the tap. Ctrl+K still shows all pins first. Uninstalling a package or
removing a pin refreshes the shortcut column.

### Background applications

Minimizing a graphical window adds it to the resident area between
Welcome and System. Its badge shows the frontmost minimized application's
symbol and the number of minimized windows across all four workspaces.
A gold dot (white with high contrast) signals unread notifications in the
shared notification center. Tap the badge to restore the pictured window
and return to its workspace. Repeat to bring back the next window. A window
hidden only because it belongs to another workspace is excluded. The badge
disappears after the last minimized application closes or is restored.

Wide title bars and task buttons use the launcher's application symbols.
Timer, Quick Notes and the sample CSV app have distinct hourglass, stacked
notes and grid symbols. Other registered apps retain their catalog icon
numbers. Compact buttons prioritize text and the group count.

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
| switcher.inc | On-demand window thumbnails and switcher cards |
| wallpaper.inc, state-policy.h | Optional wallpaper and desktop file access rules |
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
