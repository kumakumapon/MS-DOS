# Protected processes, IPC and streams

`K32PROC.EXE` adds bounded process services to the existing mixed manager.
It is a 24 KiB DOS resident with a checked 8 KiB callback stack. Load K386,
K32IO, K32HOST, then K32PROC before starting KGUILDR. The service also works
without KGUILDR: `KPRUN.COM` exercises a real protected shell/child and, in the
32 MiB profile, a two-child pipeline using a real-mode scheduling client.

In normal KGUI32 sessions the broker follows the live K32MUX03 directory.
Any PM32 slot can be a parent or a child. The fixed profiles and KPRUN keep
using the original K32MUX02 table of two or four mixed execution slots.
Each child still has its own CR3, backing, guarded stack and file owner.
KSH32, KTOOL32 and PROCTEST each request a 64 KiB heap budget. The loader
accounts for image pages, static data (including the shell's 1 MiB redirect
buffer) and stacks separately. A blocked pipeline can keep all five stages
live without reserving a full 4 MiB physical window per stage.

## Application contract

Include `tools/k38632/sdk/process.h`. New process-aware applications use ABI
258, feature 512 plus common I/O feature 256, and `package.py --process`.
`KSH32.EXE`, `KTOOL32.EXE` and `PROCTEST.EXE` declare features 783. The standalone
single-application K32RUN deliberately rejects that capability; use a manager
client. Old ABI 256/257 applications can still be started without inherited
streams. Inheriting streams requires feature 512, otherwise startup fails with
38 and the proposed endpoints are released before any child instructions run.
This prevents an old raw-console writer from silently producing an empty
redirected file. Existing GUI and standalone applications keep their old I/O.

System call 18 retains the 64-byte K32Io envelope. Operations 32 through 42 are
INFO, SPAWN, WAIT, CANCEL, SEND, RECEIVE, PIPE, READ, WRITE, CLOSE and ALLOW_PEER.
Identity
comes from the trusted host's actual physical allocation and epoch, checked
against the manager's slot generation. User requests cannot supply an owner,
physical pointer, host handle or manager command. All payload pages are checked
in the caller's current map before transfer. The module accepts only the
trusted K32HOST sender and checks its real-mode stack canary on every call.

- Process and endpoint handles are opaque positive tokens from a monotonic
  counter. Exhaustion returns 75 instead of wrapping into an old authority.
- The broker shares 12 records among independent roots, queued children, live
  children and completed children awaiting collection. SPAWN leaves one free
  record for another root. A single root can therefore track up to ten
  children, subject to available memory. Exhaustion of records returns
  `-11`. A queued launch owns endpoint copies but consumes no XMS.
- `k32_spawn` uses existing slots. `k32_spawn_expand` also sets SPAWN bit 2
  to request a new PM32 slot when a dynamic desktop has no free slot.
  A failed launch returns START_FAILED through WAIT. Fixed profiles report
  code 11 when full. A failed expansion reports code 8. The parent keeps its
  own handles, address space and execution state.
- SPAWN accepts one uppercase ASCII 8.3 `.EXE` name plus arguments, at most 126
  command bytes plus NUL. Paths, devices and unbounded argument strings are
  rejected. The existing packaged-app loader performs full validation. Native
  unprotected DOS executables are not executed by this service.
- WAIT is nonblocking (`-11` while pending). A completed wait returns the exit
  code and reason and reaps the child. Reasons are exit, fault, cancellation,
  start failure, or external replacement. A replaced slot returns code 116,
  never the new occupant's status. Only the parent can wait or cancel a child.
- Parent exit, fault or forced End cancels descendants and closes their stream
  copies. Cancellation rechecks generation/physical/epoch before stopping a
  slot. Failed resource closure retains ownership for retry. A zombie keeps
  only its bounded result until its parent waits or exits.
- Each recipient can queue up to eight FIFO messages of 1–64 bytes. The
  shared pool has 16 payloads. Only parents, children and one explicitly
  admitted peer can send. ALLOW_PEER accepts a live peer token or zero to
  revoke access. Queue or pool exhaustion returns `-11`. A short destination
  leaves the message queued. Process exit releases all its unread messages.
- Six pipes each hold 512 bytes, with at most ten owned endpoints per process.
  Reads/writes transfer at most 256 bytes and can be partial. Full/empty live
  streams return `-11`; empty streams with no writers return EOF (zero), and
  writes with no readers return EPIPE (`-32`). Endpoint direction, ownership,
  stale tokens and inherited copies are checked separately.

The SDK offers cooperative wait loops and process-aware getchar/putchar/printf.
EOF never falls through to keyboard input. Legacy direct syscall-1 console
writes are unchanged; stream-aware programs use the process SDK stdio helpers.

## Scheduler integration

INT 2F D3A0 returns AX=3A0D. BX=0 discovers the versioned `K32PROC2` record.
BX=1 handles a trusted request without DOS launch or scheduling. BX=2 pumps
deferred work outside K32HOST and DOS callbacks, at most one launch per call.
The 48-byte record reports the newly started slot plus one at offset 40, zero
for no launch, or 65535 for an expansion request. KGUILDR then allocates a
matched GUI page and host slot and retries the queued launch with BX=3.
If allocation or launch fails, the broker closes the child's endpoint copies
and KGUILDR releases any speculative slot before returning to the desktop.

Real-mode manager clients must pump after scheduling and before reusing slots.
KGUILDR does this at its regular service boundary and before explicit
Create/Restart. KPRUN demonstrates a headless client. The manager command
prefix is saved/restored across every launch/stop. InDOS, real-mode, reentry
and canary checks refuse unsafe entry. Only browser diagnostics read the
published state. Applications receive opaque tokens.

## KSH32

Choose **F2 → 32-bit shell** to start `KSH32.EXE` in a GUI terminal, or use `/C "command"` for one batch command.
Try these commands after entering the shell.

```text
KTOOL32.EXE echo hello | KTOOL32.EXE upper >OUT.TXT
KTOOL32.EXE cat <OUT.TXT >COPY.TXT
KTOOL32.EXE cat <OUT.TXT | KTOOL32.EXE upper | KTOOL32.EXE cat | KTOOL32.EXE cat | KTOOL32.EXE wc
bg KTOOL32.EXE wait
bg KTOOL32.EXE count
jobs
```

Pipelines can contain up to five external commands. The shell uses up to
four links between children plus two pipes to pump stdin and stdout. It
closes each transferred endpoint as soon as the queued child has its own
copy. KGUI32 can grow its execution table on request if memory permits.
A shortfall cancels partial pipelines and releases all of their endpoints.
Arguments can be quoted. Input and output redirection each accept one 8.3
name in Work. Paths, wildcards, devices, `&` and command lists are unsupported.
Its maximum line is 126 bytes and the existing startup argument limits apply.
KTOOL32 provides echo, binary cat/upper, wc, exit, IPC and diagnostic wait/fault modes.

The interactive shell tracks four background jobs. `bg` accepts one command
without pipes or redirection. `jobs` lists each token, command prefix and
state. Use the displayed decimal token in place of `N` below.

- `cancel N` cancels just that child and keeps its result available.
- `wait N` waits for that child, prints the exit code and reason, updates
  `status`, then clears the result. Ctrl+C interrupts the wait and keeps the
  job running.
- With exactly one active child, `cancel` or `wait` may omit its token.
  When the list is full, `bg` can reuse the oldest completed entry.
  The new job receives a fresh token, so stale commands cannot affect it.
- `exit` cancels and reaps remaining children. `help` summarizes the syntax.

Foreground stdout returns to the shell's console. Console/inherited stdin is
relayed through a bounded queue; Ctrl+D supplies EOF. Ctrl+C cancels and reaps
foreground children and returns to the prompt. End closes the shell and its
descendants. Stream backpressure yields to the other tasks.

Output redirection collects at most 1 MiB. The shell captures the original
revision before launch and saves through the common TMP/BAK protocol only after
all children exit normally with code zero and stdout reaches EOF. A failed
child, cancellation, overflow, stale revision, full disk or save failure keeps
the original. Failed common saves retain their recoverable temporary file.
Input is a bounded ordinary read, not an immutable file snapshot. DOS rename
does not promise power-loss atomicity. The shell reports a status for each
external command and exposes readonly CPU-produced diagnostic counters.

## Validation

`make -C tools/kproc test` runs the production policy under ASan/UBSan, including
token exhaustion, private messages, partial/wrapped/full streams, EOF/EPIPE,
orphan cancellation, generation reuse and parser failures. K38632 tests validate
the actual packaged applications, capability refusal and resident stack bounds.
PROCTEST executes real CPL3 pointer/permission/size refusals, old-ABI child
startup, exit/wait, IPC, 70001 binary bytes, fault/cancel and capacity refusal.
KVEXT covers DOS display/input. Browser/Canvas/persistence tests run only in
GitHub Actions; do not start local preview or a local browser server.

The shell E2E blocks all five children on stdin, checks six live streams
and verifies the redirected counts after EOF. It also checks targeted job
cancellation, exit codes, ambiguous selection and cleanup on shell exit.

The process-only trusted envelope uses its final word for HOST's actual slot, not file-handle accounting. Expanded HOST banks swap the first two near views during a callback; only the explicitly selected producer is inspected, with physical address, epoch and manager generation retained. Common file I/O continues to use the final word for handle accounting.
