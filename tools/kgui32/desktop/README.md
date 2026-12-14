# Desktop implementation

The PM32 desktop owns the session, drawing and event state in `desktop.c`.
Private implementation files are included in one translation unit so the
freestanding desktop keeps its static state private. There is no new guest
ABI. The application registry is still in `shell-ui.c`.

| Source | Responsibility |
| --- | --- |
| windows.inc, input.inc | Child lifetime, frame requests, pointer capture, keyboard and gesture dispatch |
| frames.inc | Root and child window decorations and paint order |
| compositor.inc | Layer collection, occlusion, wallpaper, dirty strips and presentation |
| shell.inc, notices.inc | Bars, status, shell pages and notifications |
| commands.inc | Launch, recent items, pins, session actions and focus |
| builtins.inc | Welcome, launcher, shortcuts and System monitor |
| policy.h | Pure geometry, selection and formatting helpers used in host tests |

Run `make -C tools/kgui32 all test` from the repository root. The translation
generator scans the private includes, and the stack budget check reads the
post-LTO reports. Keep changes to hit testing paired with scene tests and
check both video modes using the webnp2 desktop and menu suites.
