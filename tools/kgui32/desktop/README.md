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

### D14 memory and paint pressure

The desktop samples XMS once per guest second. The smaller of free XMS
and its largest contiguous extent selects a raster budget of 448 KiB,
192 KiB below 2 MiB, or zero below 1 MiB. Recovery has a 256 KiB margin.
The raster pages belong to the already reserved desktop heap. Freeing
them makes room for live frames inside that heap, without changing the
size of the XMS allocation. Hidden owners and their children lose derived
pixels first. Their drawing commands remain available for replay.
A failed optional allocation bypasses caching for three timer samples.

The History view shows Gap KiB (free XMS outside the largest block,
not necessarily lost memory) and Need ~KiB for another instance of the
selected live GUI app (image + 20 KiB, excluding optional caches). A
missing measurement or unsuitable selection displays --.

After 30 quiet samples with the same unused last owner (8 samples at
eight or more slots, 4 below 2 MiB contiguous XMS or 32 KiB DOS,
2 below 1 MiB or 16 KiB respectively), the driver can
return trailing GUI client pages to conventional memory. Live DOS banks,
captured windows and active shell interactions prevent unsafe shrinkage.
The periodic check also releases unused DOS terminal pairs after a driver
ownership check and halves the child table while the upper half is empty.
Live child indexes stay fixed. Free RAM remains available for immediate
manual reclamation. Frame allocation tries to shed optional desktop caches
before falling back to a full conventional client record. The compositor
releases and counts shared stage and pixel buffers as soon as the last
private video view disappears.
GuiState +472 (KGU1) reports the last successful idle trim delay, cumulative
4 KiB pages of scratch automatically released and peak XMS gap in KiB at
+476, +480 and +484 respectively.

For KG_INPUT_CLOSE clients, Alt+F4 and the title button keep the window
open and show a timer on the close button until cancellation or release.
The client queue protects the pending quit from overflow. GuiState +452
exposes five u32 values: guarded requests, completed requests, cancelled
or superseded requests, peak feedback ticks and peak token-release ticks.
The last two use the 24-bit 307200 Hz guest clock. Token release excludes
the subsequent repaint and does not by itself imply XMS reclamation.

The existing debugger prefix is unchanged. Seven little-endian u32 fields
at offset 368 report KPC1, raster budget in bytes, cumulative hidden pages
freed, optional allocation failures, free KiB outside the largest XMS
extent, sample count and automatically returned slots. Separate XMS pools
also contribute to the extent gap, so it is not a leak counter.

### D14 expanded GUI records and compact snapshots

On GUI growth the desktop offers a page-aligned 4 KiB application frame
from its own heap to GUI_CAPACITY operation 1. The loader checks the
entire writable page. A successful growth pins that page until the
driver has trimmed the slot. Restarting an owner clears the frame-valid
flag. A failed write restores the previous client metadata. Base slots,
DOS expansion, older desktops and growth without a spare heap page keep
the original 4 KiB DOS allocation.

With a frame page, the loader allocates only the last 1 KiB of the old
record in DOS memory. Its segment is biased by 192 paragraphs so that
claim, metadata and restart command offsets do not change. The final
KiB of the clipboard page stores 256 directory entries (little-endian
u16 biased segment and u16 desktop page number, zero for DOS frames).
The other three KiB remain reserved for text and the two file buffers.
Task Manager estimates 5 KiB of DOS memory per new compact GUI slot,
including its host bank. Fallback may require another 3 KiB per slot.

GUI_SNAPSHOT version 4 uses the v3 buffer capacity. Registered graphical
owners with a matching generation can return only the 80-byte prefix
and a positive result of memory KiB plus one. A change of generation or
a DOS session returns the full view. KGE1 at GuiState offset 396 records
compact replies, background compact replies and current XMS frame pages
as three little-endian u32 counters after the signature.

The live task list shows +N next to the KiB count of a running PM32 program.
This estimates additional instances from that EXE's current XMS allocation,
20 KiB per-instance overhead, free client slots and DOS growth capacity. A
single image must fit the largest extent. Fragmentation and shared allocations
can change the result. The footer retains the 96 KiB baseline for comparison.

### Input under load

GUI_EVENT with both arguments zero returns the number of pending inputs
without consuming an event. With eight or more slots, background composition
checks this between bands (up to 120 rows). It can yield once before a full
pass must complete. The remaining rectangles are merged with new damage.
The scheduler requests up to four peer slices at that capacity, one while
input is queued. Older drivers reject the query and the full paint continues.

While ready, the driver publishes 0x80 plus the low two sampled mouse
button bits at KG32DRV1 byte 152 (a little-endian u32). At shutdown this
word returns to its original use as the stack guard result. A browser can
wait for both edges with a bounded timeout instead of a fixed pulse.

### Launcher burst latency

Plain printable keys and backspace in Search are handled by the shell.
They need no child snapshot. When more input is queued, the desktop can
merge up to eight edits into one paint, keeping the first timestamp. Enter,
focus changes and other application events retain normal ownership checks.
The peak input sample at GuiState +420 records 307200 Hz ticks from event
timestamp to dequeue, dequeue to composition, and composition to present.
The source categories are pointer, Enter, shell key and other key. No typed
text is recorded. The GS_CREATE maximum is independent of that peak.

### Input and memory under load

At eight or more slots, ordinary printable input to a subscribed GUI
client, Ctrl+K and Alt+F4 can refresh just the focused owner. This still
checks its generation, token and child subscriptions. Every fifth such
refresh, every timer and pointer button, the task tree and shutdown use
the full directory. Enter in launcher search relies on the launcher's
own full refresh before it chooses a free slot.

With eight or more slots the switcher builds one thumbnail per paint,
starting with the selection. Missing cards retain their labels until the
next paints and cannot reuse an image from an older generation.

For each damaged band, composition starts at the highest opaque root
that covers the entire band. Partial coverage and shadows still use the
normal fragment path. Free RAM suppresses optional raster allocation for
three timer samples so the same repaint cannot undo the release.

GuiState +488 (KGR1) exposes cumulative focused snapshots (+492), bands
that skipped underlying layers (+496), and completed manual trims (+500).
A manual trim does not imply that a subsequent repaint has completed.
