# HDD application distribution (stage 3)

Status: stage 3 implemented, merged and verified in both #47 PRs.
This document records that stage. Current Files/Editor integration (#49) and
explicit Work recovery/Editor tools (#50) are described in
[FILES-EDITOR.md](FILES-EDITOR.md) and [RECOVERY-SDK.md](RECOVERY-SDK.md).

The coordinated webnp2 distribution keeps DOS, K386, K32HOST, KGUILDR and
KGUI32 on the boot FD. Move the four GUI clients and selected PM32 text
applications into APPS on a newly generated, verified KHD98 FAT16 HDD.
Retain the complete legacy FD as the explicit standalone compatibility choice.
Stage 3 did not include HDD IPL, V86 drive expansion, Files navigation or
recovery UI. Files navigation and recovery were subsequently added in #49/#50;
V86 read-only HDD drive support is described in
[HDD-READONLY.md](../k386/HDD-READONLY.md). The subsequent standalone HDD boot
profile is described in [BOOT.md](../../ports/pc98/hdd/BOOT.md).

Both the mixed manager's classification and the PM32 loader must use the same
bounded application open routine. Bare 8.3 names retain FD-root precedence,
then search APPS on a DOS-DPB-verified KHD98 drive only on missing FD files.
The optional and KGP2 package names in K32HOST resolve only under APPS, so a
same-name executable in the root cannot shadow the managed application.
Explicit paths preserve existing behavior; character devices must never be read.
Argument parsing, package/ELF validation, slot ownership and cleanup remain intact.
No CWD or default-drive changes and no mounted-disk host writes are permitted.
Critical disk errors are temporarily failed (INT 24h), with the original vector
restored on every application-open outcome. The same resolver rejects character
devices before any descriptor/header read.

The full legacy FD remains the explicit standalone choice. The compact profile
removes KGCALC, KGCLOCK, KGFILES, KGEDIT, COUNT32 and ARGS32 from FD and packages
them read-only under APPS on the new HDD. Old workspace disks are not upgraded
automatically: continue using their matching full FD. At stage 3 Files browsing
was A:-only; current Files switches between the read-only A: root and Work.

Acceptance: native tests and both repository CI; generated provenance and hashes;
no relocated app copies on the distribution FD; actual PEGC/Cirrus launches,
calculator, clock, Files and Editor; HDD save/reopen/cold boot; PM32 arguments,
missing/corrupt app rejection and restart/cleanup; FD compatibility and unchanged
normal KDESK images. Keep PRs draft while any acceptance condition is incomplete.
Integration order: MS-DOS first, successful main CI, then webnp2 and its
post-merge CI/publication. Follow the user-authorized scope for each change.

## Managing optional HDD applications

Open **Kuma → Manage → Packages** or press **P** in App manager. Select
**Timer**, **Quick Notes** or a KGP2 package and confirm **Install**. **Cancel** is selected
initially. After installation, use **Ctrl+K** to find the app. Close its running
instances before updating or removing it. For the two original apps, **Update** copies the available
package again, even when it matches the installed copy. **Remove** deletes
only the managed executable. The source package and Work files remain on disk.

The desktop rebuilds optional registrations at boot and refreshes them after
changes. Timer and Quick Notes use positions 19 and 20 of the legacy catalog.
KGP2 entries are discovered separately by ID. An entry
already supplied by the distribution catalog takes precedence. The manager
does not rewrite `KGAPPS.DAT` or import arbitrary EXEs. A disk without these
packages continues to boot with its existing app catalog.

### Distribute a client without rebuilding the OS

KGP2 accepts an independently built PM32 GUI client. Use the existing
[client SDK](CLIENT-SDK.md) and produce a `K32EXE01` client EXE first.
Choose a permanent eight-character ID, `KX` followed by six uppercase ASCII
letters or digits. Keep that ID and filename across releases. Two packages
with the same ID describe releases of the same app. Check for conflicts
before copying files.

From `tools/kgui32`, these commands package a private copy of the timer as
an example. Only the client needs to be built.

```sh
make build/KGTIMER.EXE
python3 kgp.py build/KGTIMER.EXE KXTIME01.KGP --title "My Timer" --version 1 --icon 1
```

A document handler can add `--extension CSV`, `--extension TXT` or
`--extension BMP` if it implements that file type and the desktop's
[document argument convention](APP-REGISTRY.md). Omit the option for
other clients. Icon numbers are 0–10. Titles contain 1–19 printable ASCII
characters. Version numbers are positive 32-bit integers. The manager
displays the available release and the installed release. It does not
download updates or enforce increasing version numbers.

1. Back up the HDD. On a **stopped** guest, copy just `KXTIME01.KGP`
   into `APPS` on the application HDD or the standalone boot HDD.
   Leave `KGAPPS.DAT`, the FD and existing executables intact.
2. Boot KGUI32. Open **Kuma → Manage → Packages** and select the app.
   Confirm **Install** only if you trust the source. Find the app in
   the launcher and open it. Installation copies the verified package to
   the same basename with the `.EXE` extension. It remains registered
   on the next boot even if you remove the source KGP offline.
3. To update, replace only the KGP offline, boot, close the running
   program and confirm **Update**. Keep enough space for a staged copy.
   A successful update retains one previous executable as `.OLD`.
   Rollback swaps the installed and previous releases. Removing the
   app deletes both managed releases and preserves the KGP and Work data.

**Trust boundary.** A local HDD and a matching checksum give no evidence
about the publisher. Install only packages from sources you have checked.
Installed applications run with the PM32 capabilities in their header,
which may include writing Work files. KGP2 provides no application signing,
network verification or separate per-app Work sandbox. The desktop alone
can submit management operations. User applications cannot request package
installation through the normal Work API.

### KGP2 layout and desktop interface

KGP2 retains the client's MZ stub, `K32EXE01` ABI 257/258 header and
unchanged ELF overlay. The total size must fit 65,536 bytes. Fields use
little-endian integers. The FNV-1a checksum covers the entire file excluding
bytes 48–55. The normal K32HOST loader performs final ELF, page permission
and resource checks on launch.

| Byte range | Value |
| --- | --- |
| 40–47 | The eight-character package ID |
| 48–55 | Eight uppercase hex digits of the checksum |
| 80–95 | Client ABI, header length, ELF offset, ELF size, feature mask |
| 160–163 | `KGP2` |
| 164–171 | Release number and icon, each a 32-bit integer |
| 172–191 | NUL-terminated ASCII title |
| 192–195 | NUL-terminated `TXT`, `BMP`, `CSV` or empty |
| 200–223 | Optional `K32RES01` resource record, required for ABI 258 |
| 224–EOF | Client ELF |

For `K32_IO_PACKAGE` keep `offset=0`. Set `flags=6`, leave `name` empty
and supply a writable buffer in `data` with up to 4,096 bytes in `bytes`
(a multiple of eight). The returned byte count covers unique eight-byte
candidate IDs without terminators. A full-size request holds up to 512 IDs.
A result of `-28` means the directory outgrew the request.

For each candidate, put its NUL-terminated ID without an extension in
`name`, set `flags=0` and point `data` at a writable
[`K32Package`](../k38632/io.h). Set `bytes` to its size. A successful
status returns 52 bytes. The descriptor gives available, installed and
previous versions (zero when absent), available size in bytes or installed
size if the source is absent, and the current ABI, features, icon, title and
association. Installed metadata takes precedence so a staged update cannot
change the running version's document handlers.

The original status bits and commands still apply. Bit 5 means an OLD
release is present. Bit 6 warns of a malformed source alongside a valid
installed program. Return the original status fields with `data=bytes=0`
and the selected operation in `flags`. Operation 5 swaps the installed
EXE with OLD. After a failed publication select **Recover**. BAK holds the
previous executable until the new EXE is in place. Recovery can restore
a missing EXE or finish rotating BAK to OLD. Inspect unresolved conflicts
on a backup before manually changing any of the files.

### Legacy Timer and Quick Notes interface

Only the desktop host exposes `K32_IO_PACKAGE` (12). Submit a zeroed `K32Io`
with `version=1`, `size=64`, `operation=12`, `flags=0` and the selected `offset`.
The broker constructs all paths under `\APPS` on the verified HDD.

| Offset | Package | Installed executable |
| --- | --- | --- |
| 0 | `KGTIMER.KGP` | `KGTIMER.EXE` |
| 1 | `KGNOTES.KGP` | `KGNOTES.EXE` |

The status reply supplies a bit mask in `exists`. Bits 0 through 3 indicate
EXE, KGP, BAK and TMP respectively. Bit 4 means the installed EXE and the KGP
differ. `length` and `hash` identify the EXE by size and 32-bit FNV-1a digest.
`token` covers the package set. Return that same reply with only `flags`
changed to 1 (install), 2 (update), 3 (remove) or 4 (recover). A stale state
returns `-116`. Refresh status after each operation.

A KGP contains a PM32 MZ executable up to 64 KiB with `K386APP1`, `K32EXE01`
(ABI 257 or 258) and an ELF overlay. The title starts at byte 40 with the
seven-character app ID and a space. Bytes 48–55 contain eight uppercase hex
digits giving the FNV-1a checksum of bytes 96 through EOF. These checks detect
corruption and mismatched names. They provide no publisher authentication.
The normal PM32 loader validates the ELF when the application starts.

### Interrupted updates of the two legacy packages

K32IO writes a new TMP in 4 KiB chunks, closes it, then reads it back and
checks its length and digest. It renames the previous EXE to BAK before
publishing the TMP. If publication fails, it attempts to rename BAK back to
EXE. An unsuccessful rollback preserves the backup for explicit recovery.

With leftover files, select **Recover** before changing the installation.
Recovery prefers BAK when the EXE is missing. With only TMP available it can
finish installation if TMP matches the distribution package. It never replaces
an existing EXE. It removes a leftover BAK only when the EXE matches the KGP,
and discards a staged TMP only when that TMP matches the KGP. A malformed or
unrelated file at a reserved name blocks the operation and remains untouched.
Preserve a copy of the HDD before inspecting such conflicts outside the manager.
