# V86 verified HDD reads and new Work documents

V86 accepts A: and the KHD98 volume identified through the actual DOS DPB and
resident driver record. A matching label/file on an unrelated volume is not
sufficient. The broker never formats a disk or changes host DOS's
current drive or directories. Writes and metadata changes are confined to the Work paths below. Private CON/NUL and
console output retain their existing behavior.

### SAVE and CREATE NEW

With K32IO loaded, type `SAVE A:\WORK\DOSNOTE.TXT first note` in DOS Shell
on a standalone HDD (use B: for the FD + APPS HDD profile). The shell adds
CRLF. Use TYPE or Editor to read the result. The V86 broker accepts AH=5Bh
(CX=0) for a new DOS*.TXT, DOS*.CSV or DOS*.DAT in the verified Work root or its existing DOS subdirectory, then AH=40h writes
of 1–1024 bytes up to 128 KiB total, and AH=3Eh to commit. Only one V86
writer is active. Handle duplication, inheritance and seek are denied.
The K32IO transaction holds the same TMP lock as PM32. Existing documents,
TMP and BAK block creation. A forced end cancels the transaction. A failed
commit can leave a TMP for inspection. Check each write and the close result.

Use `REPLACE A:\WORK\DOSNOTE.TXT revised` to update an existing
document. This restricted AH=3Ch (CX=0) returns file not found for a
missing target. It uses the same path and write limits as SAVE. The driver
checks the original length and hash again before swapping TMP into place
with BAK rollback. Empty replacements and in-place writes are unsupported.

Use `PATCH A:\WORK\DOSNOTE.TXT 1 X` to overwrite bytes from zero-based
offset 1 without adding CRLF. AX=3D02h opens an existing Work document
as a private TMP copy. AH=3Fh reads staged bytes, AH=42h seeks relative
to start, current position or EOF within [0, length], and AH=40h can
overwrite or append up to a file size of 128 KiB. Check CF after each
operation including close. No-write closes discard the copy. Failed
writes cancel publication even when a later close is attempted. No
sparse writes, duplication or inheritance. AH=40h with CX=0 truncates
a 3D02h staging file at the current position, including position zero.

AH=56h renames a regular document between permitted paths without replacing
a destination. AH=41h moves it to the Files trash (WORK\KTRASH). Restore
with Files. Pending TMP/BAK files block these changes. Directories, other
extensions and the clone-only V86OUT marker path are excluded.

### Guest memory compatibility

INT 2Fh 4300h/4310h advertises a guest-local XMS entry for functions
00h through 11h. Lock and unlock nest up to 255 times. The first
lock pins the driver block. DX:BX identifies a stable guest-only range.
It cannot be used for host DMA or as a real-mode pointer. Locked blocks
reject free (ABh). Exit also releases outstanding locks.

INT 67h supports 40h through 48h, 4Bh, 4Ch, 5000h and 5700h (move). AH=41h
returns C000h. AH=44h maps logical page BX of handle DX into slot AL
(0..3), or unmaps it for BX=FFFFh. Each 16 KiB slot aliases the same
pinned storage used by 5700h, including when two slots map the same
page. Mapping is private to the current PSP. EXEC starts unmapped and
restores the parent's frame on return. Free revokes all matching slots.
Unmapped access faults the guest. DOS broker buffers still require
conventional RAM. AH=47h saves one map per handle. AH=48h consumes it.
Releasing a mapped block clears saved references before reuse. AX=5000h
validates up to four logical-page/slot pairs at DS:SI before applying any
entry. AX=5001h accepts segments C000h, C400h, C800h and CC00h
instead of slot numbers. An invalid segment leaves the entire map intact.

XMS 0Fh shrinks through the driver without needing another block.
Growth copies in 16 KiB slices, preserving the token and zeroing the tail.
The quota is checked against the final size. Growth still requires a
temporary free handle and driver space for the replacement.
Failure leaves the original usable. Functions 01h/02h claim/release the
private HMA (FFFF:0010..FFFF). Functions 10h/11h divide D000h..DFFFh
into first-fit runs of 4 KiB pages. The first request reserves 64 KiB
and one handle. Releasing the last run returns the pool. Only allocated
pages are accessible. A20 starts enabled. Calls 03h/05h enable, 04h/06h
disable and 07h senses the per-process virtual gate. Disabled accesses
alias the first 64 KiB of private RAM. Local and global calls control the
same flag without nesting.
No host memory manager or device mapping is exposed.

Both services share the KX quota (8 MiB and eight handles per VM).
Free counts are upper bounds subject to driver availability and EMS
alignment overhead. Transfers require one conventional endpoint, one owned
extended block and at most 4096 bytes. XMS moves require an even length.
The monitor checks each transfer and revokes handles at process exit.

## Use and distribution

In webnp2's standalone HDD profile the boot root and verified HDD are A:.
Choose DOS Shell and use `CD \APPS` or `TYPE A:\WORK\NOTE.TXT`.
See [standalone HDD boot](../../ports/pc98/hdd/BOOT.md).
In the compatibility compact-FD + APPS-HDD profile, choose DOS Shell.
Use the displayed HDD letter (normally B:), for example `B:`, `CD \APPS`,
`DIR`, or `TYPE B:\WORK\NOTE.TXT`. A root DOS application can be launched with
an explicit verified HDD path. A missing bare FD-root program may resolve under
the verified HDD's APPS directory. A found but invalid/device/I/O-failed FD file
never falls back to HDD. The standard six shipped APPS remain unchanged; the
E2E suite adds DOS programs/data only to private copies of marked test volumes.

The explicit full-FD profile still works without HDD. The existing KDESK/386
FD profile remains an FD-only boot configuration; its shared broker can use the
HDD when a verified KHD98 driver is installed. Arbitrary HDD formats remain
outside this profile. No automatic upgrade of a user's saved disk occurs.

## DOS contracts

Each VM owns its default drive plus A:/HDD current directories. A new root starts
in its program's directory; nested EXEC shares that VM's drive/directories and
inherits owned read-only file handles. Child termination restores the parent's
CPU/PSP, DTA/search state and handles, while file cursors retain DOS duplication
semantics. Another VM's drive/directory state is independent.

Supported services include drive select/query (0Eh/19h), get-CWD/CD (47h/3Bh),
read-only open/read/close/seek/duplicate, attributes, owned FindFirst/FindNext,
and root/nested EXEC. Drive-relative, absolute and rooted paths are canonical
ASCII 8.3 paths. Devices, UNC, wildcards in directories, malformed/overlong paths
and drives outside A:/the verified HDD are rejected. Search continuation retains
its original verified drive and checks the owner's private DTA state.

This is a bounded DOS subset, not complete DOS/BIOS compatibility. Disk BIOS
access is not forwarded. V86 uses the K32IO broker for bounded Work operations. All disk services run at the serialized real-mode boundary with a temporary
fail-critical-error handler; INT24 is restored on every outcome.

## Memory and validation

The mailbox/session wire and public 4096-byte XMS transfer contract remain
unchanged. Stack guards at E800h and F800h protect the 4 KiB real and 8 KiB
protected stacks. The monitor and shared paging structures total 94 KiB. The private scratch
buffer is 1024 bytes; larger reads/transfers and environments are staged in
bounded pieces. Guest zero initialization seeds 32 bytes and copies only already
zeroed, disjoint XMS ranges, avoiding a resident 1 KiB zero table.

Native tests cover private paths/drives, devices, bounds, full public XMS
transfers, zeroing and failures. VDOS.EXE is an actual V86 MZ probe whose bounded
statistics are captured from the executing guest PSP. Paired webnp2 CI covers
70,001-byte HDD reads, >64 KiB seek, nested EXEC and 1501-byte environments,
inherited file cursor, private DTA, writable-attribute file write denial, FD
precedence, original COMMAND.COM on HDD, two V86 contexts, mixed PM32 progress,
forced/fault/normal cleanup and byte-identical FD/HDD on PEGC/Cirrus.

Browser E2E runs in GitHub Actions. Do not start npm run preview in this chat.

### D14 clone test exception

On a private KHD98 copy,
adding the exact eight ASCII bytes `V86TEST1` to `APPS/V86TEST.TAG` enables
INT 21h AH=5Bh (CX=0) for one new file, `WORK/V86OUT.TXT`, on that drive.
This is an explicit media opt-in, not authentication. Do not add the marker to
a production image. Existing output is never replaced. One V86 writer across
both sessions may send 1–1024 bytes per AH=40h call, 128 KiB total.
Reads while open, duplication, inheritance and seeking are refused. Closing
or reaping the owner releases the handle. The same K32IO transaction and lock now cover the probe.

AH=36h resolves DL=0 using the VM's current drive. Invalid or unverified drives
return AX=FFFFh. K386 XMS operation 6 (SDK kapp_xms_size) returns the size in
KiB of an initialized token belonging to this session and PSP.

### Per-program DOS startup

A root launch looks for DOSCFG.TXT in WORK on the verified HDD (A: when
there is no verified HDD). Use Editor or KSH32. One record per line:

~~~text
KVTERM.COM 2 4 3
~~~

Match the executable basename including extension, ASCII case insensitive.
Separate fields with one space. Priority is 0 low, 1 normal or 2 high.
The next digit limits shared XMS/EMS allocations to 1 through 8 MiB,
including children. It does not reserve RAM. The initial KV98VID text mode
is 0 for 80x25, 1 for 80x20, 2 for 40x25 or 3 for 40x20. Programs may
change modes and users may change priority after launch. The last valid
matching line wins. Delete matching lines to restore defaults on relaunch.
Missing files and files over 1023 bytes are ignored. KVTERM.COM 4 checks
EMS and XMS availability for this example before drawing its test pattern.
