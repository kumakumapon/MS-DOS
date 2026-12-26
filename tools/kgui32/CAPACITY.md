# Execution and memory profiles

The default 16 MiB webnp2 profile starts two mixed V86/PM32 slots plus the
independent protected desktop. The 32 MiB profile enables four mixed slots
automatically. For a fixed four-slot profile at 16 MiB, exit to DOS with F10 and run
`KGUILDR KGUI32.EXE /4`. The desktop remains a separate context. Existing DOS applications,
CPL3 virtual addresses (00800000h–00BFFFFFh), per-process 4 MiB PM32 limit,
and all v1 record sizes and offsets are unchanged.

INT 2Fh/D392h (BX=0, AX=392Dh, ES:DI) discovers K32MUX02 version 2, 264 bytes.
The first 152 bytes retain command/key/path offsets. It publishes capacity,
profile, and four pointers each to the actual backend view, PM32 record, unified
usage and CPU frame. These are privileged real-mode records, never user APIs.
BX=1 dispatches the bounded command. Command 15 accepts 010Ah for automatic growth, 2 for the original pair,
4 for a mixed bank when sufficient XMS is available, 0104h for a fixed
four-slot bank, 0108h for dynamic mode and 0109h to add a PM32 slot.
In dynamic mode 010Bh enables V86 on slots 3 and 4 after their PM32
views exist. 010Ch adds slots 5 and 6, 010Eh adds slots 7 and 8 and
0110h adds slots 9 and 10. For larger banks use 0300h plus the desired
even count to append one pair. The separate range avoids the 0120h trim
commands. D38B
and K32MUX02 still publish at most four entries. For each extra pair
the host reads six private addresses from the capacity reply (views,
usage records and frames). K32MUX03 publishes each live view as usual.
For slots beyond the legacy table, usage.reserved is 1 for V86 and
0 for PM32. 010Dh releases the last idle V86 pair above four independently
of its PM32 entries. The launcher does this before starting a PM32
application to return conventional memory. Extension pairs form a stack of DOS allocations.
They reuse the primary pair's page tables and two aligned page directories
in a shared 12 KiB allocation. Swapping the resident context directly with
the selected bank removes a 9,472-byte scratch copy. Only one V86 context
executes at a time.
Each entry rewrites all guest RAM and graphics mappings before dispatch.
The backing allocations and saved registers remain private. 0120h + count retains a prefix of the directory. The host
checks every removed slot before freeing any storage.
Invalid capacities fail 87, insufficient XMS or conventional RAM fail 8, and
shrinking occupied extra slots fails 5. Standard applications declare a heap budget, so a PM32 owner takes its real
size (about 0.1 MiB for the Calculator, up to about 2.6 MiB for Files) instead of
4100 KiB. The desktop package keeps the same virtual addresses and reserves
at most 2.5 MiB of XMS including its cache heap, stack and alignment.
Unbudgeted test applications keep the whole window.
Automatic expansion requires 24 MiB of total free XMS and a contiguous
4100 KiB block before worker creation. Explicit expansion allocates the extra
conventional control banks and checks XMS against each executable's actual
requirement at launch. A combination that exceeds available XMS fails at the
individual launch. Allocation failure rolls back all control allocations.
The GUI attempts expansion before
creating workers, exposes feature bit 16, and releases its expansion after
ending only the worker generations it owns. Pre-existing expanded managers and
foreign workers remain owned by their caller.

D391h/K32MUX01 (200 bytes), D390h/K32HOST1 (7584 bytes), D386h/K386ABI1
(4240 bytes), D387h/K386SYS1 (1084 bytes) remain valid for the original two
slots. D391 cannot change capacity or address slots 2/3. D38Bh/K386EXT1 is the
additive V86 backend bank descriptor (64 bytes); it provides four stable view,
usage and frame pointers. Its bounded operations use the legacy command box.
The unified manager schedules all active slots with smooth weighted fairness.

Extra control state lives in separately owned conventional RAM. Only one pair
is loaded into the resident near area during a synchronous operation, and busy
publication blocks observation/re-entry until the original pair is restored.
Each active task still owns its XMS block, private page tables and handles.
Page-permission metadata uses one byte per page; hardware PTEs remain 32 bit
and reconstruct physical offsets from the fixed private mapping. Physical XMS
allocations may extend to 32 MiB; supervisor mappings and user bounds do not
expand. Both resident linker stack guards remain enforced. Real-mode C uses
4-byte stack alignment; the protected application ABI is unchanged.

GUI_SESSION, GUI_SNAPSHOT and graphical client envelopes accept 0–capacity-1.
Generation/token checks apply to every slot. The 48-byte GUI_EVENT is retained;
a 64-byte form appends two extra states and counters. Graphical client queues,
tokens and frame buffers occupy separate private far pages, including slots
2/3. The clipboard remains shared only through the explicit clipboard API.
Closing a worker, faulting, exiting the GUI or failing midway through allocation
must reclaim handles, heap, XMS, page tables and owned conventional control RAM.

The expanded desktop provides four New DOS buttons, four taskbar entries,
four System rows and independent launch/focus/pause/resume/restart/close controls.
The default two-slot layout retains its existing coordinates.

## Automatic PM32 expansion

Normal 16 MiB and 32 MiB boots create a directory with two or four mixed
slots respectively. The launcher, Files and session restoration reuse a
free slot before growing. In Task manager, New DOS (D) launches KSH in
the first available mixed slot. Extra positions become available to DOS in pairs
as conventional RAM and XMS permit. The top bar exposes the first four.
Use Task manager for subsequent slots. Each position can also run PM32. A running or suspended owner cannot be displaced.

The desktop keeps four task records inline. Command lines, document titles
and usage history grow with the window table. If geometric growth fails,
the desktop retries with just the requested count. Reclaiming trailing
slots can shrink the table and eventually restore inline storage.
The application heap chooses the smallest adequate gap to preserve
larger contiguous regions for later allocations.

Task manager shows the largest contiguous DOS block (INT 21h/48h),
the largest free XMS block, total free XMS and per-task usage in KiB.
The gauge shows the largest block as a percentage of total free XMS.
Fragmentation or separate low and high XMS pools can reduce that share.
The 20-byte GUI_STATUS reply extends the original 16 bytes with the largest
block in KiB. Older callers can still request the original size. The KGM1
sample in desktop state at byte 328 records free XMS, largest XMS block,
largest DOS block and estimated app count, with unknown values set to ~0u.
The estimate counts idle slots and
allows 8 KiB of DOS memory per new slot, and 96 KiB plus 20 KiB of XMS
per example process. Fragmentation, executable budgets and other
allocations can change the result. The actual allocators decide admission.
Crossing below 1024 KiB free triggers a single cleanup. Desktop heap
allocation failures also evict redraw caches before retrying.
Free RAM (M) discards redraw caches and video scratch storage, returns
unused window tables to inline storage when possible and releases empty
trailing client pages and host views. Closing the last session also
triggers cleanup when extra slots exist. An added DOS pair is released
together. Slots in use retain their indices and generations. The small
directory allocation is reused across trim/grow cycles. A failed launch
returns its speculative control records while preserving the other owners.
The K32MUX03 reference table starts with the mixed slots and doubles at
capacity boundaries. Re-read the entries pointer after growth. The generation
is the process ID for a live owner. Always check it after reusing a slot.
Beyond the four legacy slots, the host stores accounting, scheduling
credit, execution state and DOS pair references with the private task
view. The GUI stores owner identity in the matching client page. V3
desktops add drawing mailboxes in groups of four and release unused
groups on shrink. The V2 shared region remains supported. K32IO links
file state on first use, removing it during cleanup.

The 256-entry address guard in K32MUX03 is not a capacity promise.
The public host views alone would need 800 KiB, more than the entire
conventional memory space. Admission depends on actual allocations.
D393 with EBX=0 reports the first 32 PM32 owners in EBX. With
EBX=4B320000h OR slot index it returns 0 or 1 for that slot. A task using
at least 10 ms yields the next dispatch to another runnable owner if any. Available DOS memory, XMS and application heaps can bind earlier.
The taskbar packs groups on the current workspace when the table grows.
The top counter opens the task manager across workspaces. The counter
shows occupied and allocated slots, not a launch limit.

The explicit `/N` profile starts with two mixed slots even at 32 MiB.
`/2` and `/4` retain fixed capacities. If the normal boot cannot allocate
the directory, the mixed slots remain available. The XMS budget is
checked per application, so the combination of running apps determines how
many can start. At 16 MiB, Calculator, Clock, Calendar, Settings, User
dictionary, Files, Editor and Images can run concurrently.

INT 2Fh/D39Dh (BX=0, AX=39DDh, ES:DI) discovers the 24-byte `K32MUX03`
directory. It publishes the live count and limit, a pointer to the array of
view and usage pointers, and a pointer to the `K32MUX02` command mailbox.
BX=1 dispatches on-demand slots through that mailbox. The previous producers
still describe the original pairs. Dynamic launches store the task context
in XMS. The initial two slots of the two-slot profile retain their private
page tables and can fall back to a conventional context if XMS allocation
fails. Existing owners and fixed profiles retain their storage mode.

The remaining dynamic PM32 owners also save three pages of mappings in
XMS. They share a 16 KiB conventional working area allocated on the first
such launch and returned when the last user exits. Only the active owner's
mapping is installed. The 512-byte segment index stays with the directory.
The initial DOS footprint is therefore 15.5 KiB lower before allocation
rounding and DOS block overhead. The estimator cannot predict whether a
new launch will require a fresh table area.

The desktop's window table preserves geometry and stacking order when it
grows. Each primary window has an ID and the slot generation that owns it.
Reusing an entry assigns a new ID and client token. The graphical client ABI
continues to expose one primary window per process. Admission failure leaves
existing owners running and frees the failed launch's task allocations. Exiting
the desktop reclaims its client pages, directory, task contexts and mappings.

The bundled FDXMS286 PC-98 binary remains unchanged and manages the low pool
below 16 MiB. KXHIGH.SYS captures/reserves the BIOS high pool first; KXMS32.SYS is an original optional supplement loaded after FDXMS286.
Only BIOS configurations advertising >=16 MiB above 16 MiB activate its separate
16–32 MiB pool. The PC-98 reserved gap is never allocated. Low handles, HMA and
A20 delegate to FDXMS286; high handles have independent bounded accounting.
High moves validate both ranges, lock any low handle, pair the old driver's A20
reference, and use 386 protected copies of at most 32 KiB with exact restoration
of CR0/GDTR/segments/IF. No DOS/BIOS is called in protected mode. XMS 2 total and
largest queries combine the two pools without claiming they are contiguous.

## Window composition

The desktop retains native-colour pixels for graphical client areas in a
448 KiB cache within its existing XMS heap. Moving a window can reuse these
pixels. Frame commits, image changes, resizing and theme changes refresh the
affected entries. The desktop evicts the least recently used canvases when
the cache fills or another desktop allocation needs room. Retained commands
remain available for replay. Large canvases can render directly into a
composition stripe.

The hardware back page holds the composition without the mouse cursor. A
pointer-only move restores the old cursor rectangle from that page and draws
the new cursor on the visible page. Scene paints and cursor moves have separate
diagnostic counters, with scene painting and input latency reported through
`KGPERF01`.

## Recovering a faulted task

Open **System → Task manager** and tap **Retry** on the faulted row.
With the keyboard, select the row and press **E**. Check the program name
and fault number before choosing an action. **Cancel** is selected initially.

- **Run (no args)** starts the same executable without the document or other
  arguments that may have triggered the fault. It creates a new generation
  in the same slot. Unsaved changes from the failed process are lost.
- **End task** closes the failed task and leaves the slot free. Use this if
  the executable also fails without arguments.

The window's **Again** command still repeats the saved command with its
arguments. A successful **Run (no args)** replaces that saved command.
Session operation `GS_RECOVER` (9) uses the broker's saved command and
ignores the caller's path. Only the owned, faulted generation can be
restarted. A stale confirmation cannot restart a task that reused the slot.
