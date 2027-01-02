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
- The broker shares a directory of up to 32 records among roots, queued and
  live children, and completed children awaiting collection. SPAWN leaves
  one record for another root, allowing at most 30 children for a single
  parent. The host's actual slots, XMS and DOS memory can run out earlier.
  Record exhaustion returns `-11`. INFO reports the directory guard in
  `exists` and per-owner endpoint budget in `flags`. The SDK helper
  `k32_process_limits` returns `-38` on older brokers without these fields.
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
  only its bounded result until its parent waits or exits. Faulted independent
  roots retain their host slot for desktop recovery. A faulted child with no
  remaining backing can release its exact host generation immediately,
  preserving the original fault code for WAIT even on a two-slot host.
- Each recipient can queue up to 16 FIFO messages of 1–64 bytes. The
  shared pool has 64 payloads. Only parents, children and one explicitly
  admitted peer can send. ALLOW_PEER accepts a live peer token or zero to
  revoke access. Queue or pool exhaustion returns `-11`. A short destination
  leaves the message queued. Process exit releases all its unread messages.
- Up to 32 pipes each hold 512 bytes. The broker shares 64 endpoints
  among owners, with a budget of 16 per process, including inherited copies.
  Reads/writes transfer at most 256 bytes and can be partial. Full/empty live
  streams return `-11`; empty streams with no writers return EOF (zero), and
  writes with no readers return EPIPE (`-32`). Endpoint direction, ownership,
  stale tokens and inherited copies are checked separately.

The SDK offers cooperative wait loops and process-aware getchar/putchar/printf.
EOF never falls through to keyboard input. Legacy direct syscall-1 console
writes are unchanged; stream-aware programs use the process SDK stdio helpers.

## Memory and cleanup

K32PROC3 keeps only the hot directory, owner identities and resource counters
in the resident segment. Separate XMS pages hold the process command records,
message payloads and pipe rings. Each bank grows independently on first use.

| Bank | Page size | Entries per page | Maximum pages |
| --- | ---: | ---: | ---: |
| Process records | 1 KiB | 8 | 4 |
| Messages | 1 KiB | 16 | 4 |
| Pipe rings | 4 KiB | 8 | 4 |

The idle broker uses no XMS. These banks consume at most 24 KiB of XMS
in addition to the unchanged 24 KiB resident allocation. A queued launch
uses a process record and any inherited endpoints, but acquires no PM32
address space until a successful launch. Each live record holds one page
reference. Collecting the last process result, draining the last message
or closing the last pipe endpoint releases the corresponding empty page.
The pump retries refused frees. Failure to grow returns `-12` without
publishing an incomplete record. Transfer failures return `-5` and leave
unread messages and stream positions intact.

The 32 MiB `PROCTEST.EXE grow` regression runs 12 waiting children under one
parent, keeps 24 messages and eight nonempty pipes outstanding, and holds five
XMS pages. Press `q` in the parent console to exit. The browser test checks
that all children and references are released and DOS regains its memory.
Host tests separately exhaust each directory, exercise low-memory and
transfer errors, and run 128 cycles with 30 children.

## Scheduler integration

INT 2F D3A0 returns AX=3A0D. BX=0 discovers the versioned `K32PROC3` record.
BX=1 handles a trusted request without DOS launch or scheduling. BX=2 pumps
deferred work outside K32HOST and DOS callbacks, at most one launch per call.
The 48-byte record reports the newly started slot plus one at offset 40, zero
for no launch, or 65535 for an expansion request. KGUILDR then allocates a
matched GUI page and host slot and retries the queued launch with BX=3.
If allocation or launch fails, the broker closes the child's endpoint copies
and KGUILDR releases any speculative slot before returning to the desktop.

BX=4 accepts ES:DI pointing to a zeroed `KpStatus` (see `status.h`) with the
physical slot and generation filled in. A matching process returns its token,
parent token and slot (256 if absent), last blocked operation, cumulative
pipe bytes, pending messages and completion status. A missing or replaced
owner returns a zero token. This read-only query is for the desktop. It
does not confer any process authority.

Real-mode manager clients must pump after scheduling and before reusing slots.
KGUILDR does this at its regular service boundary and before explicit
Create/Restart. KPRUN demonstrates a headless client. The manager command
prefix is saved/restored across every launch/stop. InDOS, real-mode, reentry
and canary checks refuse unsafe entry. Only browser diagnostics read the
published state. Applications receive opaque tokens.

## KSH32

Choose **F2 → 32-bit shell** to start `KSH32.EXE` in a GUI terminal, or use `/C "command"` for one batch command.
Up and Down recall the last 16 distinct consecutive input lines, restoring
the unfinished draft past the newest entry. `history` prints this session's
ring. Tab cycles matching command names at the prompt. Ctrl+Tab still
focuses the terminal controls and Alt+Tab switches windows.

`saveenv` explicitly writes PATH and variables as text assignments
to Work/KSHENV.TXT. Do not store secrets there. Interactive startup loads
the complete file as data first, then runs the optional Work/KSHINIT.TXT
as a batch. Only use a startup script from a trusted Work volume. The script
can override saved values and stops at the first failed command.
`KSH32.EXE /D` skips both files and disables saving in that session.
`/C` skips startup files. A stale save reports an error so another shell's
changes are kept. Close and reopen the shell to reload.

The session starts with `path TOOLS;APPS`. TOOLS resolves `echo`, `cat`,
`upper` and `wc` to KTOOL32 subcommands. APPS appends `.EXE` to other bare
commands. Select just `path TOOLS` or `path APPS` to restrict shorthand.
An explicit `.EXE` still uses the trusted 8.3 loader. PATH does not grant
directory access. Built-ins are lowercase. `set` lists shell-local variables
(PATH plus 15 names, 15 characters each, values up to 95 bytes).
`set name=value` assigns, `set name=` removes, and `%name%` expands once
before parsing. Undefined names fail. Use `%%` for a literal percent.

Save these lines in Work as DAILY.TXT and run `batch DAILY.TXT` or
`KSH32.EXE /C "batch DAILY.TXT"` to configure the next DOS launch.

~~~text
rem priority 2, 4 MiB, 40 columns and 20 rows
set app=KVTERM.COM
echo %app% 2 4 3 >>DOSCFG.TXT
cat <DOSCFG.TXT
~~~

Scripts accept up to 4096 bytes of printable ASCII or Shift-JIS with LF or CRLF.
Each line is limited to 126 bytes. Kana and complete double-byte characters
are accepted in comments, variables, file filters and shell echo. A trail
byte such as 7Ch does not open a pipeline. Child process commands still
use ASCII. Work names remain DOS 8.3.
Use foreground commands, set, path and rem. Nested batches are rejected.
The first unhandled error stops execution. Earlier committed lines stay saved.
Use `try COMMAND` to retain a result for `if errorlevel N COMMAND` (at least N).
`repeat N COMMAND` accepts 1 to 100 iterations. `if exist FILE COMMAND`
checks a readable Work file. Use one control prefix per line. Ctrl+C
stops the script even inside try.

~~~text
mkdir REPORT
copy INPUT.TXT REPORT\RAW.TXT
cd REPORT
sort RAW.TXT >SORTED.TXT
find apple SORTED.TXT >HITS.TXT
dir H?TS.* >LIST.TXT
move RAW.TXT COPY.TXT
del COPY.TXT
try KTOOL32 exit 7
if errorlevel 7 echo review >STATE.TXT
if exist HITS.TXT echo checked >>STATE.TXT
repeat 2 echo done >>STATE.TXT
KTOOL32 error 2>ERROR.TXT >OUT.TXT
cd ..
~~~

These foreground built-ins use the Files broker. `cd` shows the current
directory, `cd \` returns to Work and `cd ..` ascends one level. Work paths
may contain up to three components. Copy and move require a new destination.
`del` moves one file to Trash for recovery in Files. Wildcards * and ?
apply to `dir` only. `find` matches one literal word, `sort` compares bytes.
Both accept a filename or `<FILE` and write CRLF lines. The input limit is
32 KiB and the output limit is 1024 lines. Use redirection between these
built-ins rather than pipes. Environment and startup files stay at Work root.

`2>NAME` collects SDK diagnostics separately from stdout across a pipeline.
SPAWN with KP_STDERR (16) passes an owned write endpoint in hash. KP_WRITE
with the same flag and token zero selects that inherited endpoint.
Legacy console writes are unchanged. Both targets must be distinct.
Each file is checked and committed separately after pipeline success.
A failure saving the second file cannot roll back the first.
`>>` copies the existing Work file into the shared spool, then publishes
the combined output after success with the same revision checks as `>`.
`fg N` waits for a job and makes Ctrl+C cancel it. Existing stdin and
output bindings stay unchanged. `wait N` interrupts only the wait.

Try these commands after entering the shell.

```text
KTOOL32.EXE echo hello | KTOOL32.EXE upper >OUT.TXT
KTOOL32.EXE cat <OUT.TXT >COPY.TXT
KTOOL32.EXE cat <OUT.TXT | KTOOL32.EXE upper | KTOOL32.EXE cat | KTOOL32.EXE cat | KTOOL32.EXE wc
bg KTOOL32.EXE wait
bg KTOOL32.EXE cat <OUT.TXT | KTOOL32.EXE wc >COUNT.TXT
jobs
service start KTOOL32.EXE count
service list
```

Pipelines can contain up to five external commands. The shell uses up to
four links between children plus two pipes to pump stdin and stdout. It
closes each transferred endpoint as soon as the queued child has its own
copy. KGUI32 can grow its execution table on request if memory permits.
A shortfall cancels partial pipelines and releases all of their endpoints.
Arguments can be quoted. Input and output redirection each accept one 8.3
name in the current Work folder. Redirection paths, wildcards, devices, `&` and command lists are unsupported.
Its maximum line is 126 bytes and the existing startup argument limits apply.
KTOOL32 provides echo, binary cat/upper, wc, exit, IPC and diagnostic wait/fault modes.

The interactive shell starts with space for four background jobs and grows
the table on its own heap when all entries are live. The actual limit depends
on memory, available process records, descriptors and execution slots.
A failed startup releases any partial chain and leaves running jobs in place.
Prefix a command or pipeline with `bg` to run it alongside the prompt.
A redirected pipeline without an input file receives EOF. Simple commands
without redirects or pipes retain their own console. Use `>NAME.TXT` to
capture output in Work.

- `jobs` shows tokens, command prefixes, stage and byte counts, and results.
  A pipeline keeps its first token even if its first child exits early.
- `cancel N` cancels the entire selected job and retains its result.
- `wait N` waits for that job, prints the exit code and reason, updates
  `status`, then clears the result. Ctrl+C interrupts the wait and keeps
  the job running.
- With exactly one active job, `cancel` or `wait` may omit its token.
  When the table is full, the oldest completed entry can be reused.
  A new job receives a fresh token, so stale commands cannot affect it.
- `service start COMMAND` starts a resident job scoped to this shell.
  `service list` shows just these jobs. `service stop N` accepts only a
  service token. A service can remain active while the prompt is idle,
  the shell is minimized or a foreground command runs. It never starts
  automatically at boot or outlives the owning shell.
- `exit` cancels and reaps remaining jobs and services. `help` shows syntax.

Foreground stdout returns to the shell's console. Console/inherited stdin is
relayed through a bounded queue; Ctrl+D supplies EOF. Ctrl+C cancels and reaps
foreground children and returns to the prompt. End closes the shell and its
descendants. Stream backpressure yields to the other tasks.

Concurrent redirects share a 1 MiB buffer in independent 4 KiB page chains.
Discarding one chain releases only that job's pages. The shell captures the original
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
cancellation, exit codes, ambiguous selection, a background Work pipeline,
service start and stop in a fifth job, and cleanup on shell exit.

The process-only trusted envelope uses its final word for HOST's actual slot, not file-handle accounting. Expanded HOST banks swap the first two near views during a callback; only the explicitly selected producer is inspected, with physical address, epoch and manager generation retained. Common file I/O continues to use the final word for handle accounting.
