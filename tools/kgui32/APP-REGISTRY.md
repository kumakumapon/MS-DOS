# KGUI32 application registry (KGA1)

The desktop reads APPS/KGAPPS.DAT once from the verified application HDD.
It opens the fixed file read-only through desktop service 19. The service
takes no path from the guest. FD-only boots and missing or invalid catalogs
use the built-in list generated from apps.tsv. Each profile uses the same
executable loader. Registration does not install an executable.

## Add a launcher

Copy apps.tsv, preserve the order of its 11 standard rows and append one
tab-separated line. An example using an existing installed executable is

    QuickCalc	簡易電卓	0	KGCALC.EXE	-

Run `python3 registry-build.py custom.tsv output` with an existing output
directory. Place the resulting KGAPPS.DAT in APPS in an offline copy of the
HDD, leaving the FD unchanged. Reboot and use the extra Welcome button or
Ctrl+K. The normal build uses `make all` and ships the generated file on both
application HDDs. The 12-slot limit matches the pin and recent-app format.
Slot order is persistent. Removing slot 12 hides its history without
invalidating other recent items.

The fields are English name (1–19 printable ASCII bytes), Japanese name
(1–23 Shift-JIS bytes), icon index (0–10), uppercase bare DOS 8.3 EXE name,
and supported types (-, TXT, BMP or TXT,BMP). Only the existing KGEDIT.EXE
memo shortcut may carry an argument and it cannot be a document handler.
Register only clients implementing the KGUI32 document argument convention.
Files and recent documents pass the volume and validated relative path to
the registered handler. When multiple handlers match, select one by tap or
arrows and Enter, or dismiss with Esc. Old clients using KG_EDIT_DOCUMENT
retain the legacy broker.

## Disk format

Four ASCII bytes KGA1, then 11 or 12 records of 68 bytes each, then a
little-endian FNV-1a 32-bit checksum over all preceding bytes. Each record
starts with a zero-based stable slot, icon index, type mask (TXT=1, BMP=2)
and zero reserved byte, followed by NUL-terminated fields of 20, 24 and
20 bytes for English, Japanese and command. Both document types must have
a handler. The checksum detects corruption. It does not authenticate a disk.
