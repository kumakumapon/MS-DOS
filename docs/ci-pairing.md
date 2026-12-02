# Paired MS-DOS / webnp2 CI references

Status: maintained. Native workflows currently use webnp2 master-line commit
`60e4fd59d6b7f915647fcf054d9514b6b59c5375`. CI checks its ancestry against master.
Never pin a development-only branch: it may disappear after branch deletion/GC.

The KGUI32 window and input release builds its HDD and FD images from MS-DOS
`0cb26c21de8bb518345cb62ed84fed1199660bf1`. [Paired webnp2 PR](https://github.com/kumakumapon/webnp2/pull/93)

1. Choose an immutable webnp2 commit reachable from `origin/master` and set the
   same full SHA in both `pc98.yml` and `pc98-dos4.yml`. Fetch master history and
   run `git merge-base --is-ancestor <sha> origin/master` in the webnp2 checkout.
2. Run the native PR's DOS 2/4 build/boot checks. Merge it, then wait for main CI.
3. Set webnp2's `scripts/prepare-msdos4-cpanel-ci.sh` `source_commit` to that
   merged MS-DOS main commit. Its CI builds media from clean sources and records
   the exact native commit and hashes in the generated manifests.
4. Merge webnp2 only after all browser checks pass; wait for master CI and Pages.
   Record both merged commits and the native source SHA in the PR acceptance.
5. When changing the emulator/bridge itself, advance the native workflows to the
   new master-line webnp2 SHA in a follow-up PR and repeat native boot checks.

This staged update avoids circular commit dependencies. Native CI validates its
explicit emulator pin; webnp2 E2E validates the new distribution against the new
native pin. They are separate, recorded checks rather than an implicit latest.
The DOS verifiers load their Playwright adapter from the pinned webnp2 checkout.
Browser/emulator servers run inside bounded Actions jobs.

DOS 4 CI also runs the MZ builder unit suite and uploads native SDK, GUI, video,
process and HDD OEM build artifacts. PR concurrency cancels superseded work;
main runs and their diagnostics are retained. Artifact replacement permits reruns.

Native validation runs on main pushes, pull requests and manual dispatch. Branch
pushes are covered by their PR, avoiding duplicate native builds. The CI-only
Vite command executes Node directly so the exit trap owns and terminates the
actual server process. Browser assertions and media inputs remain unchanged.

DOS 4 publishes the host Editor, scene and draw checks independently. The native
build produces one image. Two fresh runners check its manifest digest and boot
private copies at clk=8. One runner keeps KDESK file operations, recovery and
reload in one browser. The other boots DOS, Filer and Editor, then checks KDESK
Calculator, Clock and displayed-frame redraw in a fresh browser. The native
application suites and IBM/QEMU Filer use the same source-built kernel outputs.
The `build-and-boot` check joins the KDESK reports and requires both groups.
The combined `msdos4-pc98` artifact keeps the original report and screenshot
paths and includes the utilities report and each server log.
