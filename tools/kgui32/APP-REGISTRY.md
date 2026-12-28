# KGUI32 application registry

## Legacy KGA1 catalog

The desktop reads APPS/KGAPPS.DAT once from the verified application HDD.
It opens the fixed file read-only through desktop service 19. The service
takes no path from the guest. FD-only boots and missing or invalid catalogs
use the built-in list generated from apps.tsv. Each profile uses the same
executable loader. Registration does not install an executable.

## Add a launcher

Copy apps.tsv, preserve the order of its 11 standard rows and append up to nine
tab-separated lines. An example using an existing installed executable is

    QuickCalc	簡易電卓	0	KGCALC.EXE	-

Run `python3 registry-build.py custom.tsv output` with an existing output
directory. Place the resulting KGAPPS.DAT in APPS in an offline copy of the
HDD, leaving the FD unchanged. Reboot and use Ctrl+K or Kuma → Manage. The first extra slot
also appears on Welcome. The normal build uses `make all` and ships the generated file on both
application HDDs. Keep slot order stable across updates. Removed slots are
filtered when loading history and defaults. Avoid reusing a slot for an
unrelated app.

Kuma → Manage (Ctrl+Shift+K then A) lists installed entries in catalog order, followed by external packages.
Tap a registered app to launch, or use Pin or Ctrl+P. Select TXT, BMP or CSV
with a tap or left/right arrows. Tap a handler or press Enter to make it
the default for Files and Recent. Repeat to clear the check mark and
restore the chooser. Esc closes the panel. Changes persist on writable
Work HDDs. The existing KGUIPINS.DAT stores the same KGP1 header followed
by a little-endian word. Bits 0–19 are pins, 20–24 and 25–29 are one-based
TXT and BMP slots. Zero means no preference. Invalid or incompatible slots
are ignored. The history layout stays at 12 most recent apps.

The fields are English name (1–19 printable ASCII bytes), Japanese name
(1–23 Shift-JIS bytes), icon index (0–10), uppercase bare DOS 8.3 EXE name,
and supported types (-, TXT, BMP or TXT,BMP). Only the existing KGEDIT.EXE
memo shortcut may carry an argument and it cannot be a document handler.
Register only clients implementing the KGUI32 document argument convention.
Files and recent documents pass the volume and validated relative path to
the registered handler. When multiple handlers match, select one by tap or
arrows and Enter, or dismiss with Esc. Old clients using KG_EDIT_DOCUMENT
retain the legacy broker.

## External KGP2 entries

Use the [SDK packer](HDD-APPS.md) to distribute a separate PM32 GUI
application. The desktop allocates one entry per detected package ID
(up to 512 in one 4 KiB enumeration). No external app needs a free KGA1
position. A duplicate legacy command retains precedence. A confirmed
change rescans installed metadata. Adding a new KGP file to an offline
image takes effect on the next boot.

The six digits following KX form a base-36 number. Adding 20 gives a
stable key disjoint from KGA1's zero-based positions. The key survives
directory reordering and updates. Keep each ID unique to its application.
When a new pin or default needs one of these keys, KGUIPINS.DAT uses a
KGP2 header, the legacy settings word, three little-endian 32-bit default
keys for TXT, BMP and CSV (zero for none), then one word per external pin.
Removing the last extended setting returns to the 8-byte KGP1 format.
KGUIHIST.DAT version 2 uses the same keys in the existing 12 recent entries.
Only apps present on the current disk are restored. Documents retain their
own paths and pins. Format values are 0 for TXT, 1 for BMP and 2 for CSV.

### Build the standalone CSV example

From the repository root run `make -C tools/kgui32 csv`. Copy
`tools/kgui32/build/KXCSV001.KGP` into APPS on a copy of a compatible
offline HDD, boot and choose Kuma → Manage → Packages. Install CSV Viewer.
Launch it without arguments for sample data, or open a CSV through Files.
A document handler receives `@-` and a path for Work, or `@A` through
`@Z` and a drive-relative path. The sample exports a new Work file with a missing-file precondition, treats the first row as headings and displays Shift-JIS text.
The limits are 65,535 input bytes, 512 rows including the header and 16
columns. Quoted commas and doubled quotes are decoded. Quoted line breaks
are displayed as spaces. Select a cell, sort by tapping its header, filter
by typing ASCII, and copy up to 1,024 bytes with Ctrl+C or Copy.

Edit a cell with Ctrl+J and apply with Enter. Ctrl+T totals numeric cells
in the visible column. Ctrl+S creates SHEET00.CSV through SHEET99.CSV
in Work, preserving source order, all filtered rows and literal formulas.
Editing accepts up to 39 bytes per cell. Integer formulas support addition
and subtraction up to seven digits. See [Daily work](DAILY-WORK.md).

## KGA1 disk format

Four ASCII bytes KGA1, then 11 to 20 records of 68 bytes each, then a
little-endian FNV-1a 32-bit checksum over all preceding bytes. Each record
starts with a zero-based stable slot, icon index, type mask (TXT=1, BMP=2)
and zero reserved byte, followed by NUL-terminated fields of 20, 24 and
20 bytes for English, Japanese and command. Both document types must have
a handler. The checksum detects corruption. It does not authenticate a disk.
