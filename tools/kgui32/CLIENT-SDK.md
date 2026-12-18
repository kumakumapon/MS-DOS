# KGUI32 graphical client SDK, wire ABI 1

現在のタップ操作・アプリ拡充は [WINDOW-MENU.md](WINDOW-MENU.md) を参照してください。

KGCALC.EXE and KGCLOCK.EXE are independent protected-mode applications.
They run in the existing two K32HOST slots (private 4 MiB each), alongside
the dedicated 4 MiB CPL3 desktop. The desktop alone composes pixels and owns
hardware access. Client code never receives another task's pointers, VRAM,
I/O permission or the server's transfer buffer. Configure 16 MiB XMS.

## Build and use

```
make -C tools/k38632 all test
make -C tools/kgui32 all test
```

Start K386.EXE, K32HOST.EXE and KGUILDR.EXE, with KGUI32.EXE, KGCALC.EXE and
KGCLOCK.EXE on A:. The optional WebNP2 KGUI32 image contains all of them.
Welcome is a minimal launcher: Calculator, Clock and DOS Shell use the first
free/owned-ended slot. A full pair reports busy without ending either task.
F2 returns to Welcome. Ctrl+K opens application search. The taskbar restores either application.

The calculator uses the existing KDESK fixed-decimal arithmetic (four fraction
digits, overflow/divide-by-zero checks), rebuilt without its real-mode UI.
Use its buttons or keys, for example `6*7=`; C clears, Backspace edits, and Q
exits. The clock reads cached DOS wall time through its service, supports a
12/24-hour button or T, and Q exits. All app computation and event handling
execute in that app's private CPL3 context.

Title drag, bottom-right resize and minimize operate on the managed task
window. Stop/Resume/End/Again and Ctrl+P/R/E keep their existing meanings;
Again restarts the successful root including arguments. Run/Ctrl+L requires
ending the current root before replacing it. Client close/exit releases its
canvas and leaves an ended task window available for Again. The title-bar X
ends the root and closes its task window. F10 always returns to DOS.
Tab, F2/Ctrl+K and Ctrl+L/P/R/E are reserved by the desktop. Other keys,
including Q/T/S, reach the focused client. GUI clients receive Ctrl+C as a
key; text sessions retain their existing interrupt behavior.

## Application API

Include `sdk/kgui.h`, link `sdk/kgui.c` and the existing PM32 CRT, and use the
same app.ld/386/freestanding/no-FPU flags as this Makefile. Package with:

```
python3 tools/k38632/package.py APP.ELF APP.EXE --abi 257 --features 39 --client
```

The PM32 descriptor remains kind 3 / ABI 0101h. Feature bit 32 requires the
GUI-client service; bit 16 remains exclusive to the desktop itself. K32RUN
and KGUILDR reject client packages. K32HOST refuses a client without a live
server before replacing a V86 root or allocating its XMS backing. Ordinary
PM32 programs keep their existing APIs and feature mask 15.

| Function | Behavior |
| --- | --- |
| kg_open(title,w,h) | Create one managed canvas, return positive opaque token. Read actual dimensions with kg_width/height. |
| kg_begin() | Reset this application's pending drawing list. |
| kg_rect / kg_text / kg_button | Append bounded RGB fill, Shift-JIS text or labelled button commands. Button IDs are app-defined integers. See JAPANESE.md. |
| kg_present() | Submit the complete retained frame in one call, up to 40 commands. |
| kg_poll(event) | Return 1 for an event, 0 for none, negative error; always refresh viewport and seconds-of-day. |
| kg_close() | Release this application's canvas/token. Process return releases remaining private resources. |

Use `sdk/widgets.h` and link `sdk/widgets-draw.c` for role-based buttons.
`kw_draw_button(rect, id, label, role, state)` supports
`KW_PRIMARY`, `KW_SECONDARY`, and `KW_DANGER`. Combine the state bits
`KW_FOCUSED`, `KW_PRESSED`, and `KW_DISABLED` as needed. A keyboard
focus frame adds four bounded rectangle commands to the frame budget.
A disabled button draws its surface and label without registering a hit.
Labels are fitted at whole Shift-JIS character boundaries.
`kg_button` continues to submit the standard secondary appearance.
See the [desktop guidelines](../../docs/design-guidelines.md).

### Shared keyboard and pointer controls

Keep a zero-initialized `KwPanel` for each live toolbar or dialog. Set
`panel.focus` to the initial control ID, or zero for text entry outside the
panel. Rebuild after a resize or a change of page or language.

1. Call `kw_reset(&panel)` to clear the layout and preserve the focus ID.
2. Use `kw_cell(bounds, columns, rows, index)` for a grid with four-pixel
   gaps. Register up to 24 visible items in Tab order with `kw_add`. Use
   unique positive signed IDs. A null label registers an app-painted field
   or list. Translated labels must stay valid until `kw_paint` returns.
3. Call `kw_paint(&panel)` before `kg_present()`. A failed registration
   rejects the layout with -22. Missing or disabled focus moves to an
   enabled item. Focused buttons take one command, including the marker.
   Disabled buttons take two commands and expose no button ID.
4. Subscribe to `KG_INPUT_TAB | KG_INPUT_MODIFIERS`. Route input to the
   active panel only. `kw_panel_event` returns `KW_MOVED` for Tab or
   Shift+Tab, a positive button ID for a tap, Enter or Space, and zero for
   other input. A pointer press inside a field sets focus and returns zero
   so the field can handle the press. Keep document Tab and IME composition
   in the editor until the user enters the toolbar with Ctrl+Tab.

The panel is local to the client. Existing frame limits, command formats
and button hit testing are unchanged. The bundled freestanding i386
programs use a four-byte stack boundary in every 32-bit compilation unit.
They link only the matching runtime, without system libraries or SSE.
Selected clients use link-time optimization to fit on the complete FD.
Shared objects include machine code for consumers that still use ld.

### D7 controls

Use `kw_layout(panel, bounds, &root, ku_labels, label_count)` to rebuild a
panel from a tree of `KwNode` values. A grid with one column stacks children.
Use one column per child for a horizontal row. Other column counts create
multiple rows. Padding is inside each grid and adjacent cells have a four-pixel
gap. The panel retains the resulting bounds, translated labels and focus ID
until the next rebuild. Keep label strings alive through `kw_paint`.

```c
const KwNode modes[] = {
 {.id=10, .label="Solid", .role=KW_RADIO+(mode==0)},
 {.id=11, .label="Grid", .role=KW_RADIO+(mode==1)}
};
const KwNode rows[] = {
 KW_GRID(2,0,modes),
 {.id=12, .label="Paint", .role=KW_SWITCH+!!paint}
};
const KwNode root = KW_GRID(1,4,rows);
if (kw_layout(&panel, bounds, &root, ku_labels, sizeof ku_labels / sizeof *ku_labels))
 return -22;
return kw_paint(&panel);
```

The SDK accepts up to six levels of grids and 24 controls. A bad layout
blocks input until rebuilt. Depth-first order defines Tab traversal. Use
English keys from `ui/strings.tsv`. Rebuild on resize, including language
and size changes. The compositor fits the largest available font and uses
the desktop theme. See the two Settings pages for a complete client.

- Register a checkbox, switch, radio button or tab with `kw_choice`. Keep the current value
  in the app model and update it when the panel returns the ID. Place a
  tab or radio group in consecutive slots. Left and Right activate adjacent
  enabled choices of the same kind. Update the group's model on each ID. The selected indicator and the keyboard focus mark are distinct.
- Register a slider as a null-label field and pass events to
  `kw_slider_event` before processing the panel and canvas. Use a last
  step in 1..65535. Draw the same bounds with `kw_draw_slider`. A press
  captures movement up to release, resize or focus loss. Arrow keys move
  one step and Home/End select the limits. Images maps the four positions
  to 50%, 100%, 200% and 400% without resampling the saved pixels.
- For a two-column `KwTable`, fill the row-ID array and set `list.count`.
  Call `kw_table_layout` on every frame and register `table.body` as a
  field. `kw_table_header` uses two consecutive button IDs. Pass column
  1 or 2 to `kw_table_sort` on activation, or 0 to reapply the current
  order after enumeration. The sort keeps the selected ID. The caller
  draws the cells over `kw_table_selection` and draws `table.scroll`.
  `kw_table_event` handles selection and scrolling. Two cells per row
  and at most nine visible rows keep Save As within the 40-command limit.
- Pair a `KwInput` with `KiIme` from `sdk/ime-field.h`. Give the active
  composition priority over the panel. `kw_ime_key` returns 0 for
  unhandled events, 1 for a consumed key and 2 for a successful edit.
  Pass the visible candidate count per page for number keys.
  `kw_ime_commit` inserts a whole Shift-JIS sequence. When it cannot fit
  in the 63-byte field the text and the pending conversion remain intact.
- Use a separate `KwPanel` for `kw_confirm`. Reset focus to the Cancel
  ID each time the dialog opens. Supply a discard ID for Save/Discard/Cancel
  or zero for Replace/Cancel. Only explicit acceptance may write to disk.

No per-pixel traps are used. Frames are retained by the server and remain
available during movement, occlusion and minimize. Hidden clients continue
executing; hidden drawing damage is omitted. A resize delivers current canvas
dimensions. If resize races a frame, error -22 leaves the old frame intact;
poll and redraw using the latest dimensions. The sample clients do this.

Mouse events are button transitions with canvas-relative coordinates and the
hit button's control ID; this first API does not stream motion/capture.
Keyboard, resize and focus events have separate types. Each owner has 16
queued events, consecutive resize notifications coalesce, and overflow drops
the oldest record and is counted. The wall-clock field is cached at safe
native loop boundaries, including when no event is queued. No DOS call is
made from the graphical callback.

## Transport and ownership

Client syscall 13 takes EBX=request, ECX=3144 bytes (KgRequest), and returns
EAX signed result. The complete user range must be mapped writable, including
query requests. `sdk/protocol.h` defines version, size and fixed-width fields.
OPEN validates title and preferred size. FRAME validates command count,
operation, signed bounds, 24-bit RGB and NUL-terminated printable text before
changing any retained data. Current viewport bounds are enforced. Return
values include -14 bad range, -22 malformed/bounds, -16 occupied window,
-116 stale window/generation and -38 unavailable/unsupported service.

The host copies the request through its existing validated XMS transfer,
stamps a native-only envelope with actual slot/generation, and calls the
transient INT 2F D394h service. User-supplied slot/generation cannot select an
owner. The server also requires its own loader-owned matching generation and
window token, so a client cannot control another or a recycled slot.
Client permission never grants desktop calls 64..72.

KGUILDR installs the callback only while its desktop is live, preserving the
previous vector. The callback uses a separate D000-DFFF native stack below
the existing protected stack, borrows the loader's 4096-byte buffer and only
validates/copies bounded data. It never enters DOS/BIOS, schedules a task or
renders. Retained frames use a separate 8 KiB conventional allocation rather
than growing the 64 KiB resident host. The native linker guards both modules'
stack boundaries. The desktop receives snapshots through call 71 and posts
owner-checked events through call 72.

Host exit/End/fault notifies the server before reclaiming the task, removing
its token/events. GUI exit/fault/forced stop ends matching owned generations,
restores the vector, frees the arena, and performs the existing graphics,
conventional and XMS cleanup. The single CPU serializes all callbacks at real
mode boundaries; there is no DOS IRQ scheduling or shared writable disk API.
The underlying DOS/driver layer remains real mode, with bounded PM32 slices.

## Verification and limits

Native tests cover command bounds, malformed text/RGB, ownership/stale tokens,
atomic rejection, queue bounds, resize coalescing, EXE parser capabilities and
module/stack layout. KGBAD.EXE issues 14 actual CPL3 negative/identity checks,
including real low/RO/overflow pointers and a supplied real peer token.
`KGUILDR KGUI32.EXE sessionapi` also tests the desktop snapshot/event boundary.
KGPROOF's live DOS parent checks no-server client refusal before its existing
foreign-owner exit/fault and DOS/XMS reclamation scenarios.

WebNP2 verify-kgui32-clients.mjs checks actual app RAM samples, CPU frames,
private CR3/backing, keyboard/mouse calculator results, clock progress, resize,
stop/resume/minimize, negative requests, write #PF and exact restart, GUI+DOS,
vector/arena/conventional/XMS cleanup and full FAT12 preservation on PEGC and
Cirrus. Existing text-session, GUI foundation, legacy and array tests remain.

The preceding sections record the original client SDK baseline. Current widgets,
clipboard, Editor/Work saves and graphical Shift-JIS are described in
[EDITOR-SDK.md](EDITOR-SDK.md), [SAVE-SDK.md](SAVE-SDK.md) and [JAPANESE.md](JAPANESE.md).
The original baseline was one graphical canvas per application in two mixed slots, with ASCII
8x16 text, RGB fills/buttons and read-only files. Multiple windows per client,
text-entry/menu widgets, Japanese/IME, clipboard, image surfaces, save/write
services, more slots and larger heaps are later milestones. No Windows APIs,
resources or binaries are used. Saved user disks and the original kernel are
not changed.


SDK 2 adds opt-in input, widgets and a read-only root browser without changing
the version-1 wire layouts. See [BROWSER-SDK.md](BROWSER-SDK.md) for the controls,
capability negotiation and directory ABI. SDK1 packages remain supported.

SDK3 adds the temporary editor and reusable picker; see [EDITOR-SDK.md](EDITOR-SDK.md) for lifecycle, keyboard and clipboard contracts.

## Secondary windows and drawing v2

Check `KG_CAP_WINDOWS` and `KG_CAP_DRAW_V2` after `kg_open`. `KgWindowSpec`
defines the title, client size and position relative to the primary window.
`kg_window_create` returns a positive window ID. Use that ID with
`kg_window_set` to update its title and geometry and with `kg_window_destroy`
to close it. Each app can open four secondary windows. The desktop grows the shared
child table from two entries on demand, up to four per scheduler position.
Window IDs, generation and token remain stable when records move. A failed
allocation returns -8 without discarding the previous table.

Ordinary secondary windows accept focus and can be dragged or resized. A
dialog blocks input to its owner's other windows. A popup closes on an outside
click. Tooltips display content without taking focus. Each owner can have one
dialog and one popup. The taskbar groups secondary windows with their primary
window. Closing the primary or ending the process also releases its windows and
any in-progress frame.

`kg_poll` keeps the 32-byte event structure. Call `kg_event_window` after a
successful poll to identify the recipient. The primary has ID 0 for input and
drawing. Secondary windows receive their own mouse coordinates and resize
dimensions. The close button and outside-click dismissal publish
`KG_WINDOW_DISMISSED` with the dismissed ID.

Call `kg_frame_target(id, width, height)` before `kg_begin` to select a v2
target. Use ID 0 and dimensions 0 to build a v2 frame for the primary window.
The existing primitive calls are available on v2 frames. `kg_line` accepts
two endpoints, `kg_outline` draws a one-pixel rectangular border, and
`kg_clip` and `kg_clip_reset` control the clipping of subsequent commands.
Clipping also bounds button hit targets. Call `kg_frame_default` to resume
v1 drawing on the primary window.

The wire uses aligned, length-prefixed records for up to 256 commands or
8 KiB per frame. Each 1 KiB message carries a frame start, a contiguous range
of bytes, or a commit. The desktop checks the actual process generation and
client token for every message. It replaces the displayed frame after the
complete command list validates. An incomplete or rejected upload leaves the
previous frame available.

Editor and Images use independent child windows for Save As and save
confirmation. Editor uses a popup for IME candidates. Both can use the
original inline controls when connecting to the v1 SDK on older media.

### Window chrome, text measurement and gestures

Graphical windows start the canvas 30 pixels below the outer top. The DOS
terminal keeps its process toolbar. Classic, High contrast and Dark use the
same window control geometry. The Settings preference keeps its existing
on-disk values for Classic and High contrast.

Check `KG_CAP_CHROME_INPUT` before using the extended v2 commands.
`kg_round_rect(x,y,w,h,radius,color)` fills a rounded rectangle. A radius up
to 64 must fit both dimensions. `kg_gradient(x,y,w,h,top,bottom)` interpolates
RGB channels vertically, including both endpoints. Both commands honor clipping
and replay on cache eviction. PEGC quantizes each row to its palette.

`sdk/text.h` exposes `kg_text_width(text,bytes,font)` in pixels and
`kg_wrap_line(text,bytes,pixels,font)` in bytes. The ROM and large font IDs
use the existing raster widths. Wrapping keeps Shift-JIS pairs intact, keeps
opening brackets with the next character and avoids starting a line with
common closing punctuation when there is another legal break. The caller
consumes the newline. A glyph wider than the available width occupies one line.

`KG_INPUT_GESTURES` subscribes to `KG_WHEEL`, `KG_DOUBLE_CLICK` and
`KG_CONTEXT`. Events use the receiving window's local coordinates. Wheel
`key` is a signed number of steps. Two left presses on the same window within
500 ms and five guest pixels produce a double click. Right click and the
webnp2 canvas's stationary long press open an app menu. Menu and F1 also
open it. Holding and then moving still starts a drag.

For grouped menus call `kg_menu_bar(groups)` after `kg_menu`. Supply two
persistent `KmSection` records with a title, zero-based first command and
count. Link `menu-popup.o` and keep the same array of application commands.
The All tab spans the original list. Tap a group or use Left/Right to
narrow it. Page navigation, enabled and checked bits refer to the same
commands. A context gesture requests a D1 popup near the pointer. Outside
taps dismiss it. The SDK falls back to an in-window sheet when the host
cannot allocate a popup. Title-bar taps and F1 always use the sheet.

`kg_document_window(path,volume,bitmap)` opens a validated TXT or BMP in
its own Editor or Images process. Each document has independent undo, save
state and a task window. A failed launch preserves the current document.

### Multiple regions in a retained panel

Reset once per layout. Append each independent region in keyboard order with
`KW_APPEND(&panel, bounds, &tree)`. For one unpadded grid containing only
leaves, use `KW_STRIP(&panel, bounds, &grid)` to omit the recursive walker
from small executables. Both use the application's generated label table.
`KW_ACTION(id, text, role, disabled)` declares a leaf. The ID distinguishes
leaves from grids, which share node storage. A failed append rolls back the
new region and leaves the panel in error until reset. Call `kw_paint` after
adding custom fields and regions to resolve focus and draw once.

Calculator, Clock, Calendar, Files, Editor and Images use single grids for
their principal actions. Dictionary uses stacked grids of unequal lengths.
Settings uses nested grids for preferences. Custom document, bitmap, table
and time displays retain their application-specific drawing.
