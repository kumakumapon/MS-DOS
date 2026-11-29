# Practical 32-bit applications

ABI 0102h is opt-in. ABI 0100h/0101h packages and addresses retain their
contracts. The outer 96-byte header is unchanged. Immediately before the ELF,
0102h requires the 24-byte little-endian `K32RES01` descriptor: u16 version=1,
size=24, u32 stack bytes, minimum heap bytes, u32 heap budget (0 = none). Stack
sizes are page-aligned 4–256 KiB. The loader rejects insufficient space before
allocation.

The user budget remains 4 MiB. The optional heap budget (`--heap-budget`, page
multiple, at most 4 MiB and at least the minimum heap) lowers the heap limit to
the end of the image plus the budget. The loader then allocates XMS only for the
pages the task can reach: window offsets from that limit up to the stack are a
hole with no backing, and later offsets are packed directly after it. Virtual
addresses, page permissions and the unmapped guard are unchanged; the XMS block
shrinks to the image, heap budget, stack, startup page and one alignment page
(for example 92 KiB instead of 4100 KiB for the Calculator). A zero budget keeps
the whole-window layout. ABI 0101h packages may carry the same descriptor with
stack bytes = minimum heap = 0 and a non-zero budget; they keep their one-page
stack and 0100h/0101h addresses. For 0102h, stack top is BFD000h,
the startup page remains read-only at BFD000h, and the page immediately below
the selected stack is unmapped. ELF segments and heap end before that guard.
Code is read-only; the 386 has no NX. The startup page's six former reserved
dwords expose stack base, stack bytes, guard address, requested minimum heap,
resource version=1 and reserved=0. Legacy reserved fields remain zero.

`PRACT32.EXE` requests 64 KiB stack and at least 1 MiB heap, executes a real
32 KiB stack workload and zero/fill/reallocation checks, then prints its result.
`PRACT32 hold` waits; `PRACT32 fault` deliberately writes its stack guard.
Normal exit, End and faults use the existing owner-specific reclamation.

Link `sdk/libc.c` for the explicitly prefixed memory/string, bounded format
(`%s %c %d %u %x %X %%`) and allocation subset in `sdk/libc.h`. It is not a
complete hosted C library. Allocations use the existing 64 owned allocation
slots and page-rounded backing; failed realloc retains the old allocation.
The template in `sdk/template` builds an independent application using GCC,
binutils and Python. No FPU, dynamic linking, threads or Win32 ABI is required.

Package with `--abi 258 --stack-bytes 65536 --min-heap 1048576 --debug-map
APP.debug.json`. Keep the unstripped ELF and map as build artifacts. Resolve
a recorded fault using:

```
python3 diagnose.py build/PRACT32.debug.json --elf build/practical.ext.elf \
  --exe build/PRACT32.EXE --eip 0x800000 --cr2 0xbec000
```

Both file hashes must match the map before `addr2line` runs. Actual CPU EIP/CR2
remain authoritative; this does not invent a stack trace. Internal real-mode C
uses size optimization and register arguments; all assembly-to-C entries take
no arguments. Protected application calls/CRT keep their cdecl ABI. Resident
snapshot and real/protected stack linker guards remain enforced.

## Processes and streams

The additive feature 512 process API uses ABI 258 and common I/O capability 256.
See [the process/IPC/shell contract](../kproc/README.md) and `sdk/process.h`.
The resident K32PROC service is separate from the graphical loader; KPRUN is a
real-mode headless scheduling client. The single-app K32RUN interface remains
unchanged and rejects applications requiring the process service.
