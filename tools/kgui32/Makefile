CC ?= gcc
BUILD ?= build
K32 = ../k38632
CFLAGS = -I$(BUILD) -march=i386 -malign-data=abi -Oz -ffreestanding -fno-pie -fno-pic -fno-stack-protector -fno-asynchronous-unwind-tables -fno-builtin -msoft-float -mno-sse -mno-mmx -ffunction-sections -fdata-sections -Wall -Wextra -Werror -MMD -MP
NATIVE := $(CFLAGS) -fomit-frame-pointer -flto -mregparm=3 -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 -DDOS -DPC98 -DK32_HOST -DK32_GUI
# All PM32 units here are freestanding i386, soft-float and linked without
# system libraries. Keep 4-byte stack alignment throughout each executable.
# Avoiding 16-byte call padding leaves room on the full FD for the shared UI.
CFLAGS += -fno-inline-functions-called-once -fomit-frame-pointer -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2
# Keep client code compact enough for the complete FD. The desktop uses LTO too.
# Fat objects still support probes built by the plain ELF linker.
CLIENT_MODULES = desktop layout registry history center launcher geometry draw-v2 shell-ui terminal-video scene gallery sdk widget-layout widgets widgets-draw picker i18n ime ime-field ime-user ime-store \
                menu menu-draw menu-popup recovery editor-model bitmap preferences boot-settings \
                calculator-core client-core workspace-policy workspace-services \
                io.sdk libc.sdk fs.sdk window-ui
$(BUILD)/%.app.o $(addprefix $(BUILD)/,$(addsuffix .o,$(CLIENT_MODULES))): private CFLAGS += -flto -ffat-lto-objects
LINK_CLIENT = $(CC) -flto-partition=one -m32 -march=i386 -malign-data=abi -Oz -flto -nostdlib -no-pie -Wl,--build-id=none,--gc-sections,-T,$(K32)/sdk/app.ld
all: $(BUILD)/KGUILDR.EXE $(BUILD)/KGUI32.EXE
all: $(BUILD)/KGPROOF.COM
$(BUILD):
	mkdir -p $@
$(BUILD)/runtime.o: $(K32)/runtime.S $(K32)/host-engine.S entry.S | $(BUILD)
	as --32 -I $(K32) --defsym LOADER=1 --defsym HOST=1 --defsym GUI_HOST=1 $< -o $@
$(BUILD)/driver.o $(BUILD)/sessions.o $(BUILD)/clients.o $(BUILD)/test-sessions $(BUILD)/test-video-read: ownership.h
$(BUILD)/driver.o: driver.c gui.h | $(BUILD)
	$(CC) $(NATIVE) -c $< -o $@
$(BUILD)/clients.o: clients.c client-policy.h sdk/protocol.h | $(BUILD)
	$(CC) $(NATIVE) -c $< -o $@
$(BUILD)/client-policy.o: client-policy.c client-policy.h sdk/protocol.h | $(BUILD)
	$(CC) $(NATIVE) -c $< -o $@
$(BUILD)/client-gate.o: client-gate.S | $(BUILD)
	as --32 $< -o $@
$(BUILD)/sessions.o: sessions.c gui.h | $(BUILD)
	$(CC) $(NATIVE) -c $< -o $@
$(BUILD)/%.broker.o: $(K32)/%.c $(K32)/elf.h $(K32)/services.h | $(BUILD)
	$(CC) $(NATIVE) -c $< -o $@
$(BUILD)/hardware.o: ../window/hardware.c ../window/hardware.h ../desktop-style.h desktop-palette.h | $(BUILD)
	$(CC) $(NATIVE) -DKGUI32_DRIVER -c $< -o $@
$(BUILD)/memory.o: ../window/memory.c Makefile | $(BUILD)
	$(CC) $(NATIVE) -DK32_FAST_RAM -c $< -o $@
$(BUILD)/cirrus.o: ../display/cirrus.c | $(BUILD)
	$(CC) $(NATIVE) -c $< -o $@
$(BUILD)/dos.o: ../filer/dos.c | $(BUILD)
	$(CC) $(NATIVE) -c $< -o $@
$(BUILD)/core.o: ../filer/core.c | $(BUILD)
	$(CC) $(NATIVE) -c $< -o $@
$(BUILD)/client.o: ../window/k386_client.c ../window/k386_client.h ../k386/extended.h ../k38632/manager.h | $(BUILD)
	$(CC) $(NATIVE) -DKGUI32_DYNAMIC_CLIENT -c $< -o $@
$(BUILD)/verified-disk.o: ../filer/verified-disk.c ../filer/verified-disk.h | $(BUILD)
	$(CC) $(NATIVE) -c $< -o $@
$(BUILD)/image-clipboard.native.o: image-clipboard.c | $(BUILD)
	$(CC) $(NATIVE) -c $< -o $@
$(BUILD)/driver.elf: $(BUILD)/image-clipboard.native.o $(BUILD)/video-policy.o $(BUILD)/verified-disk.o $(BUILD)/document.o $(BUILD)/clients.o $(BUILD)/client-policy.o $(BUILD)/surface.native.o $(BUILD)/client-gate.o $(BUILD)/runtime.o $(BUILD)/driver.o $(BUILD)/sessions.o $(BUILD)/loader.broker.o $(BUILD)/elf.broker.o $(BUILD)/services.broker.o $(BUILD)/services-dos.broker.o $(BUILD)/hardware.o $(BUILD)/memory.o $(BUILD)/cirrus.o $(BUILD)/dos.o $(BUILD)/core.o $(BUILD)/client.o driver.ld
	$(CC) $(NATIVE) -nostdlib -no-pie -Wl,--build-id=none,--gc-sections,-T,driver.ld,-Map,$(BUILD)/driver.map $(filter %.o,$^) -o $@
$(BUILD)/KGUILDR.EXE: $(BUILD)/driver.elf ../mz/build.py
	python3 ../mz/build.py --desktop-app 'KGUI32 native loader' $< $@
$(BUILD)/desktop.o: desktop.c $(wildcard desktop/*.inc) desktop/policy.h desktop/cache-policy.h gui.h scene.h shell-ui.h sdk/preferences.h chrome.h desktop-palette.h ../desktop-style.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -fstack-usage -m32 -I$(K32)/sdk -c $< -o $@
$(BUILD)/gallery.o: gallery.c gallery.h ../desktop-style.h $(BUILD)/ui-gallery.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -m32 -c $< -o $@
$(BUILD)/scene.o: scene.c scene.h gui.h gallery.h ../desktop-style.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -m32 -c $< -o $@
$(BUILD)/crt.o: $(K32)/sdk/crt1.S | $(BUILD)
	as --32 $< -o $@
$(BUILD)/registry-data.h $(BUILD)/KGAPPS.DAT &: apps.tsv registry-build.py | $(BUILD)
	python3 registry-build.py apps.tsv $(BUILD)
all: $(BUILD)/KGAPPS.DAT
$(BUILD)/registry.o: registry.c registry.h $(BUILD)/registry-data.h Makefile
	$(CC) $(CFLAGS) -DKG_DESKTOP -m32 -c $< -o $@
$(BUILD)/launcher.o $(BUILD)/geometry.o: $(BUILD)/%.o: desktop/%.c desktop/policy.h scene.h registry.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -m32 -c $< -o $@
$(BUILD)/history.o $(BUILD)/center.o: $(BUILD)/%.o: %.c shell-ui.h scene.h registry.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -m32 -c $< -o $@
$(BUILD)/shell-ui.o: shell-ui.c shell-ui.h scene.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -m32 -c $< -o $@
$(BUILD)/draw-v2.o: draw-v2.c draw-v2.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -m32 -c $< -o $@
$(BUILD)/desktop.elf: $(BUILD)/center.o $(BUILD)/registry.o $(BUILD)/history.o $(BUILD)/launcher.o $(BUILD)/geometry.o $(BUILD)/draw-v2.o $(BUILD)/shell-ui.o $(BUILD)/terminal-video.o $(BUILD)/desktop.o $(BUILD)/scene.o $(BUILD)/gallery.o $(BUILD)/surface.app.o $(BUILD)/crt.o $(K32)/sdk/app.ld
	$(LINK_CLIENT) -fstack-usage $(filter %.o,$^) -o $@
$(BUILD)/KGUI32.EXE: $(BUILD)/desktop.elf $(K32)/package.py Makefile
	python3 $(K32)/package.py $< $@ --abi 257 --features 23 --gui --compact --heap-budget 2097152
$(BUILD)/proof.o: proof.c ../k38632/host.h ../window/k386_client.h | $(BUILD)
	$(CC) $(NATIVE) -c $< -o $@
$(BUILD)/proof-start.o: ../filer/start.s Makefile | $(BUILD)
	as --32 --defsym COM_MEMORY_PARAGRAPHS=0x800 $< -o $@
$(BUILD)/proof.elf: $(BUILD)/proof.o $(BUILD)/proof-start.o $(BUILD)/hardware.o $(BUILD)/memory.o $(BUILD)/dos.o $(BUILD)/core.o $(BUILD)/client.o ../filer/com.ld
	$(CC) $(NATIVE) -nostdlib -no-pie -Wl,--build-id=none,--gc-sections,-T,../filer/com.ld $(filter %.o,$^) -o $@
$(BUILD)/KGPROOF.COM: $(BUILD)/proof.elf
	objcopy -O binary $< $@
$(BUILD)/test-scene: test-scene.c scene.c shell-ui.c history.c center.c registry.c desktop/geometry.c desktop/launcher.c layout.c $(BUILD)/registry-data.h registry.h desktop/policy.h desktop/cache-policy.h scene.h gui.h gallery.h ../desktop-style.h | $(BUILD)
	$(CC) -I$(BUILD) -Wall -Wextra -Werror test-scene.c scene.c shell-ui.c history.c center.c registry.c desktop/geometry.c desktop/launcher.c layout.c -o $@
$(BUILD)/test-sessions: test-sessions.c sessions.c document.c document.h $(K32)/services.c $(K32)/services.h gui.h | $(BUILD)
	$(CC) -Wall -Wextra -Werror test-sessions.c sessions.c document.c $(K32)/services.c ../kvideo/video.c -o $@
$(BUILD)/test-client-policy: test-client-policy.c client-policy.c surface.c document.c document.h $(K32)/services.c $(K32)/services.h client-policy.h sdk/protocol.h sdk/text.h | $(BUILD)
	$(CC) -Wall -Wextra -Werror test-client-policy.c client-policy.c surface.c document.c $(K32)/services.c -o $@
$(BUILD)/test-mailboxes: test-mailboxes.c image-clipboard.c gui.h sdk/protocol.h $(K32)/services.c $(K32)/services.h | $(BUILD)
	$(CC) -Wall -Wextra -Werror test-mailboxes.c image-clipboard.c $(K32)/services.c -o $@
test: all $(BUILD)/test-mailboxes $(BUILD)/test-bitmap $(BUILD)/test-surface $(BUILD)/test-scene $(BUILD)/test-sessions $(BUILD)/test-client-policy $(BUILD)/test-widgets $(BUILD)/test-editor
	$(BUILD)/test-bitmap
	$(BUILD)/test-surface
	$(BUILD)/test-scene
	$(BUILD)/test-sessions
	$(BUILD)/test-client-policy
	$(BUILD)/test-mailboxes
	$(BUILD)/test-widgets
	$(BUILD)/test-editor
	python3 test_image.py
.PHONY: all test
-include $(wildcard $(BUILD)/*.d)

# Independent graphical clients, using the same PM32 CRT and memory budget.
$(BUILD)/sdk.o: sdk/kgui.c sdk/kgui.h sdk/protocol.h ../desktop-style.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -m32 -c $< -o $@
$(BUILD)/%.app.o: apps/%.c apps/stats.h sdk/kgui.h sdk/protocol.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -m32 -c $< -o $@
$(BUILD)/calculator-core.o: ../window/utilities.c ../window/utilities.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -m32 -DCALCULATOR_TEST -c $< -o $@
$(BUILD)/client-core.o: ../filer/core.c Makefile | $(BUILD)
	$(CC) $(CFLAGS) -m32 -c $< -o $@
$(BUILD)/calculator.elf: $(BUILD)/calculator.app.o $(BUILD)/calculator-core.o $(BUILD)/client-core.o $(BUILD)/sdk.o $(BUILD)/crt.o $(K32)/sdk/app.ld
	$(LINK_CLIENT) $(filter %.o,$^) -o $@
$(BUILD)/clock.elf: $(BUILD)/clock.app.o $(BUILD)/sdk.o $(BUILD)/crt.o $(K32)/sdk/app.ld
	$(LINK_CLIENT) $(filter %.o,$^) -o $@
$(BUILD)/KGCALC.EXE: $(BUILD)/calculator.elf $(K32)/package.py
	python3 $(K32)/package.py $< $@ --abi 257 --features 39 --client --compact --heap-budget 65536
$(BUILD)/KGCLOCK.EXE: $(BUILD)/clock.elf $(K32)/package.py
	python3 $(K32)/package.py $< $@ --abi 257 --features 39 --client --compact --heap-budget 65536
all: $(BUILD)/KGCALC.EXE $(BUILD)/KGCLOCK.EXE
# Packaged separately on the application HDD, never in the FD root.
all: $(BUILD)/KGTIMER.EXE $(BUILD)/KGNOTES.EXE
$(BUILD)/timer.elf: $(BUILD)/timer.app.o $(BUILD)/sdk.o $(BUILD)/crt.o $(K32)/sdk/app.ld
	$(LINK_CLIENT) $(filter %.o,$^) -o $@
$(BUILD)/notes.elf: $(BUILD)/notes.app.o $(BUILD)/io.sdk.o $(BUILD)/libc.sdk.o $(BUILD)/sdk.o $(BUILD)/crt.o $(K32)/sdk/app.ld
	$(LINK_CLIENT) $(filter %.o,$^) -o $@
$(BUILD)/KGTIMER.EXE: $(BUILD)/timer.elf $(K32)/package.py
	python3 $(K32)/package.py $< $@ --abi 257 --features 39 --client --compact --heap-budget 65536
$(BUILD)/KGNOTES.EXE: $(BUILD)/notes.elf $(K32)/package.py
	python3 $(K32)/package.py $< $@ --abi 257 --features 295 --client --compact --heap-budget 65536
# External SDK sample. Its package can be built without relinking the desktop.
$(BUILD)/csv.elf: $(BUILD)/csv.app.o $(BUILD)/fs.sdk.o $(BUILD)/io.sdk.o $(BUILD)/libc.sdk.o $(BUILD)/sdk.o $(BUILD)/i18n.o $(BUILD)/crt.o $(K32)/sdk/app.ld
	$(LINK_CLIENT) $(filter %.o,$^) -o $@
$(BUILD)/KXCSV001.EXE: $(BUILD)/csv.elf $(K32)/package.py
	python3 $(K32)/package.py $< $@ --abi 257 --features 295 --client --compact --heap-budget 65536
$(BUILD)/KXCSV001.KGP: $(BUILD)/KXCSV001.EXE kgp.py Makefile
	python3 kgp.py $< $@ --version 2 --title 'CSV Viewer' --icon 4 --extension CSV
$(BUILD)/test-csv: test-csv.c apps/csv-model.h sdk/text.h | $(BUILD)
	$(CC) -Wall -Wextra -Werror -fsanitize=address,undefined $< -o $@
.PHONY: csv test-csv-run
csv: $(BUILD)/KXCSV001.KGP
test-csv-run: $(BUILD)/test-csv csv
	$(BUILD)/test-csv
test: test-csv-run
$(BUILD)/boundary.elf: $(BUILD)/boundary.app.o $(BUILD)/crt.o $(K32)/sdk/app.ld
	ld -m elf_i386 --gc-sections -T $(K32)/sdk/app.ld $(filter %.o,$^) -o $@
$(BUILD)/KGBAD.EXE: $(BUILD)/boundary.elf $(K32)/package.py
	python3 $(K32)/package.py $< $@ --abi 257 --features 39 --client --compact
all: $(BUILD)/KGBAD.EXE

$(BUILD)/widgets.o: sdk/widgets.c sdk/widgets.h ../desktop-style.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -m32 -c $< -o $@
$(BUILD)/widgets-draw.o: sdk/widgets-draw.c sdk/widgets.h sdk/kgui.h ../desktop-style.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -m32 -c $< -o $@
$(BUILD)/files.app.o: apps/files-link.inc
$(BUILD)/files.elf: $(BUILD)/files.app.o $(BUILD)/files-manager.app.o $(BUILD)/bitmap.o $(BUILD)/io.sdk.o $(BUILD)/libc.sdk.o $(BUILD)/fs.sdk.o $(BUILD)/widgets.o $(BUILD)/widgets-draw.o $(BUILD)/sdk.o $(BUILD)/crt.o $(K32)/sdk/app.ld
	$(LINK_CLIENT) $(filter %.o,$^) -o $@
$(BUILD)/KGFILES.EXE: $(BUILD)/files.elf $(K32)/package.py
	python3 $(K32)/package.py $< $@ --abi 257 --features 487 --client --compact --heap-budget 2097152
all: $(BUILD)/KGFILES.EXE
$(BUILD)/directory-test.elf: $(BUILD)/directory-test.app.o $(BUILD)/crt.o $(K32)/sdk/app.ld
	ld -m elf_i386 --gc-sections -T $(K32)/sdk/app.ld $(filter %.o,$^) -o $@
$(BUILD)/KGDIRBAD.EXE: $(BUILD)/directory-test.elf $(K32)/package.py
	python3 $(K32)/package.py $< $@ --abi 257 --features 103 --client --compact
all: $(BUILD)/KGDIRBAD.EXE
$(BUILD)/test-widgets: test-widgets.c sdk/layout.c sdk/widgets.c sdk/i18n.c sdk/widgets.h sdk/text.h | $(BUILD)
	$(CC) -Wall -Wextra -Werror test-widgets.c sdk/layout.c sdk/widgets.c sdk/i18n.c -o $@

$(BUILD)/KGDIRNO.EXE: $(BUILD)/directory-test.elf $(K32)/package.py
	python3 $(K32)/package.py $< $@ --abi 257 --features 39 --client --compact
all: $(BUILD)/KGDIRNO.EXE

$(BUILD)/editor-model.o: sdk/editor.c sdk/editor.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -m32 -c $< -o $@
$(BUILD)/picker.o: sdk/picker.c sdk/picker.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -m32 -c $< -o $@
$(BUILD)/editor.elf: $(BUILD)/recovery.o $(BUILD)/document.app.o $(BUILD)/workspace-policy.o $(BUILD)/workspace-services.o $(BUILD)/editor.app.o $(BUILD)/editor-model.o $(BUILD)/picker.o $(BUILD)/widgets.o $(BUILD)/widgets-draw.o $(BUILD)/sdk.o $(BUILD)/crt.o $(K32)/sdk/app.ld
	$(LINK_CLIENT) $(filter %.o,$^) -o $@
$(BUILD)/workspace-policy.o: $(K32)/workspace.c $(K32)/workspace.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -m32 -c $< -o $@
$(BUILD)/workspace-services.o: $(K32)/services.c Makefile | $(BUILD)
	$(CC) $(CFLAGS) -m32 -c $< -o $@
$(BUILD)/KGEDIT.EXE: $(BUILD)/editor.elf $(K32)/package.py
	python3 $(K32)/package.py $< $@ --abi 258 --features 487 --client --compact --stack-bytes 16384 --min-heap 65536 --heap-budget 262144
all: $(BUILD)/KGEDIT.EXE
$(BUILD)/test-editor: test-editor.c sdk/editor.c sdk/editor.h sdk/text.h | $(BUILD)
	$(CC) -Wall -Wextra -Werror -fsanitize=address,undefined test-editor.c sdk/editor.c -o $@

$(BUILD)/save-test.elf: $(BUILD)/save-test.app.o $(BUILD)/crt.o $(K32)/sdk/app.ld
	ld -m elf_i386 --gc-sections -T $(K32)/sdk/app.ld $(filter %.o,$^) -o $@
$(BUILD)/KGSAVEB.EXE: $(BUILD)/save-test.elf $(K32)/package.py
	python3 $(K32)/package.py $< $@ --abi 257 --features 231 --client --compact
$(BUILD)/KGSAVENO.EXE: $(BUILD)/save-test.elf $(K32)/package.py
	python3 $(K32)/package.py $< $@ --abi 257 --features 103 --client --compact
all: $(BUILD)/KGSAVEB.EXE $(BUILD)/KGSAVENO.EXE
$(BUILD)/save-wide.elf: $(BUILD)/save-wide.app.o $(BUILD)/crt.o $(K32)/sdk/app.ld
	ld -m elf_i386 --gc-sections -T $(K32)/sdk/app.ld $(filter %.o,$^) -o $@
$(BUILD)/KGSAVE64.EXE: $(BUILD)/save-wide.elf $(K32)/package.py
	python3 $(K32)/package.py $< $@ --abi 257 --features 231 --client --compact
all: $(BUILD)/KGSAVE64.EXE
$(BUILD)/picker.o $(BUILD)/editor.app.o $(BUILD)/save-wide.app.o $(BUILD)/save-test.app.o: $(K32)/workspace.h $(K32)/sdk/k32x.h

$(BUILD)/document.o: document.c document.h | $(BUILD)
	$(CC) $(NATIVE) -c $< -o $@
$(BUILD)/document.app.o: document.c document.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -m32 -c $< -o $@

$(BUILD)/recovery.o: sdk/recovery.c sdk/recovery.h sdk/kgui.h sdk/widgets.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -m32 -c $< -o $@

$(BUILD)/recovery-test.elf: $(BUILD)/recovery-test.app.o $(BUILD)/crt.o $(K32)/sdk/app.ld
	ld -m elf_i386 --gc-sections -T $(K32)/sdk/app.ld $(filter %.o,$^) -o $@
$(BUILD)/KGRECNEG.EXE: $(BUILD)/recovery-test.elf $(K32)/package.py
	python3 $(K32)/package.py $< $@ --abi 257 --features 231 --client --compact
$(BUILD)/KGRECNON.EXE: $(BUILD)/recovery-test.elf $(K32)/package.py
	python3 $(K32)/package.py $< $@ --abi 257 --features 103 --client --compact
all: $(BUILD)/KGRECNEG.EXE $(BUILD)/KGRECNON.EXE

# Original UTF-8 input tables and word list become bounded Shift-JIS artifacts.
$(BUILD)/ime-tables.h $(BUILD)/KGIME.DIC &: ime-build.py ime/words.tsv | $(BUILD)
	python3 ime-build.py $(BUILD)
$(BUILD)/ime.o: sdk/ime.c sdk/ime.h sdk/text.h $(BUILD)/ime-tables.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -m32 -I$(BUILD) -c $< -o $@
$(BUILD)/ime-field.o: sdk/ime-field.c sdk/ime-field.h sdk/widgets.h sdk/ime.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -m32 -c $< -o $@
$(BUILD)/editor.elf $(BUILD)/words.elf: $(BUILD)/ime-field.o
$(BUILD)/editor.elf: $(BUILD)/ime.o $(BUILD)/ime-user.o $(BUILD)/ime-store.o $(BUILD)/io.sdk.o $(BUILD)/libc.sdk.o
all: $(BUILD)/KGIME.DIC
$(BUILD)/terminal.o: ../k386/text.c ../k386/text.h ../filer/sjis.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -m32 -c $< -o $@
$(BUILD)/desktop.elf: $(BUILD)/terminal.o
$(BUILD)/test-ime: test-ime.c sdk/ime-field.c sdk/ime-field.h sdk/ime.c sdk/ime.h sdk/text.h sdk/editor.c sdk/widgets.c $(BUILD)/ime-tables.h | $(BUILD)
	$(CC) -Wall -Wextra -Werror -fsanitize=address,undefined -fexec-charset=SHIFT_JIS -I$(BUILD) test-ime.c sdk/ime-field.c sdk/ime.c sdk/editor.c sdk/widgets.c -o $@
test: test-ime-run
test-ime-run: $(BUILD)/test-ime $(BUILD)/test-ime-user $(BUILD)/KGIME.DIC
	$(BUILD)/test-ime $(BUILD)/KGIME.DIC
	$(BUILD)/test-ime-user $(BUILD)/KGIME.DIC
$(BUILD)/test-ime-user: test-ime-user.c sdk/ime-user.c sdk/ime.c $(BUILD)/ime-tables.h | $(BUILD)
	$(CC) -Wall -Wextra -Werror -fsanitize=address,undefined -fexec-charset=SHIFT_JIS -I$(BUILD) test-ime-user.c sdk/ime-user.c sdk/ime.c -o $@
.PHONY: test-ime-run

$(BUILD)/surface.native.o: surface.c surface.h sdk/protocol.h | $(BUILD)
	$(CC) $(NATIVE) -c $< -o $@
$(BUILD)/surface.app.o: surface.c surface.h sdk/protocol.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -m32 -c $< -o $@

$(BUILD)/bitmap.o: sdk/bitmap.c sdk/bitmap.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -m32 -c $< -o $@
$(BUILD)/image.app.o: apps/image.c sdk/kgui.h sdk/bitmap.h sdk/widgets.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -m32 -c $< -o $@
$(BUILD)/image.elf: $(BUILD)/picker.o $(BUILD)/workspace-policy.o $(BUILD)/workspace-services.o $(BUILD)/io.sdk.o $(BUILD)/libc.sdk.o $(BUILD)/image.app.o $(BUILD)/bitmap.o $(BUILD)/widgets.o $(BUILD)/widgets-draw.o $(BUILD)/sdk.o $(BUILD)/crt.o $(K32)/sdk/app.ld
	$(LINK_CLIENT) $(filter %.o,$^) -o $@
$(BUILD)/KGIMAGE.EXE: $(BUILD)/image.elf $(K32)/package.py
	python3 $(K32)/package.py $< $@ --abi 258 --features 495 --client --compact --stack-bytes 16384 --min-heap 65536 --heap-budget 262144
all: $(BUILD)/KGIMAGE.EXE

$(BUILD)/test-bitmap: test-bitmap.c sdk/bitmap.c sdk/bitmap.h | $(BUILD)
	$(CC) -Wall -Wextra -Werror -fsanitize=address,undefined test-bitmap.c sdk/bitmap.c -o $@
$(BUILD)/test-surface: test-surface.c surface.c client-policy.c document.c $(K32)/services.c surface.h client-policy.h | $(BUILD)
	$(CC) -Wall -Wextra -Werror -fsanitize=address,undefined test-surface.c surface.c client-policy.c document.c $(K32)/services.c -o $@

all: $(BUILD)/SAMPLE.BMP
$(BUILD)/SAMPLE.BMP: sample-bmp.py | $(BUILD)
	python3 sample-bmp.py $@

$(BUILD)/bitmap-test.app.o: apps/bitmap-test.c sdk/protocol.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -m32 -c $< -o $@
$(BUILD)/bitmap-test.elf: $(BUILD)/bitmap-test.app.o $(BUILD)/crt.o $(K32)/sdk/app.ld
	ld -m elf_i386 --gc-sections -T $(K32)/sdk/app.ld $(filter %.o,$^) -o $@
$(BUILD)/KGBITBAD.EXE: $(BUILD)/bitmap-test.elf $(K32)/package.py
	python3 $(K32)/package.py $< $@ --abi 257 --features 39 --client --compact
all: $(BUILD)/KGBITBAD.EXE

$(BUILD)/test-image-ui: test-image-ui.c sdk/layout.c apps/image.c sdk/picker.c sdk/picker.h sdk/widgets.h client-policy.c document.c $(K32)/services.c sdk/widgets.c sdk/widgets-draw.c sdk/menu.c sdk/menu-draw.c sdk/menu.h sdk/stopwatch.h ../desktop-style.h | $(BUILD)
	$(CC) -I$(BUILD) -Wall -Wextra -Werror -Wno-pointer-to-int-cast -Wno-int-to-pointer-cast -ffunction-sections -fdata-sections -fsanitize=address,undefined test-image-ui.c sdk/layout.c sdk/picker.c client-policy.c document.c $(K32)/services.c sdk/widgets.c sdk/widgets-draw.c sdk/menu.c sdk/menu-draw.c $(wildcard sdk/i18n.c) -Wl,--gc-sections -o $@
test-image-ui-run: $(BUILD)/test-image-ui
	$(BUILD)/test-image-ui
test: test-image-ui-run
.PHONY: test-image-ui-run

# Additive switchable UI; private tables include only labels used by a module.
UI_HEADERS = $(addprefix $(BUILD)/ui-,$(addsuffix .h,desktop gallery editor files files-manager settings image calculator clock timer notes calendar picker recovery widgets words menu))
$(UI_HEADERS) &: ui-build.py ui/strings.tsv desktop.c $(wildcard desktop/*.inc) desktop/policy.h shell-ui.c gallery.c apps/editor.c apps/files.c apps/files-manager.c apps/settings.c apps/image.c apps/calculator.c apps/clock.c apps/timer.c apps/notes.c apps/calendar.c apps/words.c sdk/ime.c sdk/ime-field.c sdk/picker.c sdk/recovery.c sdk/widgets-draw.c sdk/menu-draw.c sdk/menu.h sdk/stopwatch.h | $(BUILD)
	python3 ui-build.py $(BUILD)
$(BUILD)/desktop.o $(BUILD)/editor.app.o $(BUILD)/files.app.o $(BUILD)/image.app.o $(BUILD)/calculator.app.o $(BUILD)/clock.app.o $(BUILD)/timer.app.o $(BUILD)/notes.app.o $(BUILD)/words.app.o $(BUILD)/picker.o $(BUILD)/recovery.o $(BUILD)/widgets-draw.o: $(UI_HEADERS)
$(BUILD)/i18n.o: sdk/i18n.c sdk/i18n.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -m32 -c $< -o $@
$(BUILD)/desktop.elf $(BUILD)/editor.elf $(BUILD)/files.elf $(BUILD)/image.elf $(BUILD)/calculator.elf $(BUILD)/clock.elf $(BUILD)/timer.elf $(BUILD)/notes.elf: $(BUILD)/i18n.o
$(BUILD)/test-image-ui: $(UI_HEADERS)

$(BUILD)/video-policy.o: ../kvideo/video.c ../kvideo/video.h | $(BUILD)
	$(CC) $(NATIVE) -c $< -o $@

$(BUILD)/terminal-video.o: terminal-video.c terminal-video.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -m32 -c $< -o $@

$(BUILD)/test-terminal-video: test-terminal-video.c terminal-video.c terminal-video.h ../kvideo/video.c ../k386/text.c | $(BUILD)
	$(CC) -Wall -Wextra -Werror -fsanitize=address,undefined test-terminal-video.c terminal-video.c ../kvideo/video.c ../k386/text.c -o $@
$(BUILD)/test-video-read: test-video-read.c sessions.c gui.h ../kvideo/video.c | $(BUILD)
	$(CC) -Wall -Wextra -Werror -ffunction-sections -fdata-sections -Wl,--gc-sections test-video-read.c sessions.c ../kvideo/video.c -o $@
test: test-terminal-video-run
test-terminal-video-run: $(BUILD)/test-terminal-video $(BUILD)/test-video-read
	$(BUILD)/test-terminal-video
	$(BUILD)/test-video-read
.PHONY: test-terminal-video-run

$(BUILD)/io.sdk.o: $(K32)/sdk/io.c $(K32)/sdk/io.h $(K32)/io.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -m32 -c $< -o $@
$(BUILD)/libc.sdk.o: $(K32)/sdk/libc.c $(K32)/sdk/libc.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -m32 -c $< -o $@

$(BUILD)/ime-user.o: sdk/ime-user.c sdk/ime-user.h sdk/ime.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -m32 -c $< -o $@
$(BUILD)/ime-store.o: sdk/ime-store.c sdk/ime-store.h sdk/ime-user.h $(K32)/sdk/io.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -m32 -c $< -o $@
$(BUILD)/words.elf: $(BUILD)/words.app.o $(BUILD)/ime.o $(BUILD)/ime-user.o $(BUILD)/ime-store.o $(BUILD)/io.sdk.o $(BUILD)/libc.sdk.o $(BUILD)/widgets.o $(BUILD)/widgets-draw.o $(BUILD)/sdk.o $(BUILD)/crt.o $(BUILD)/i18n.o $(K32)/sdk/app.ld
	$(LINK_CLIENT) $(filter %.o,$^) -o $@
$(BUILD)/KGWORDS.EXE: $(BUILD)/words.elf $(K32)/package.py
	python3 $(K32)/package.py $< $@ --abi 258 --features 303 --client --compact --stack-bytes 16384 --min-heap 65536 --heap-budget 131072
all: $(BUILD)/KGWORDS.EXE

# Shared touch/keyboard menu remains inside each CPL3 client.
$(BUILD)/menu.o: sdk/menu.c sdk/menu.h sdk/protocol.h ../desktop-style.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -m32 -c $< -o $@
$(BUILD)/menu-popup.o: sdk/menu-popup.c sdk/menu.h sdk/kgui.h $(UI_HEADERS) Makefile | $(BUILD)
	$(CC) $(CFLAGS) -m32 -c $< -o $@
$(BUILD)/editor.elf $(BUILD)/image.elf $(BUILD)/files.elf $(BUILD)/words.elf: $(BUILD)/menu-popup.o
$(BUILD)/menu-draw.o: sdk/menu-draw.c sdk/menu.h ../desktop-style.h $(UI_HEADERS) Makefile | $(BUILD)
	$(CC) $(CFLAGS) -m32 -c $< -o $@
$(BUILD)/csv.elf $(BUILD)/timer.elf $(BUILD)/notes.elf $(BUILD)/calculator.elf $(BUILD)/clock.elf $(BUILD)/files.elf $(BUILD)/editor.elf $(BUILD)/image.elf $(BUILD)/words.elf: $(BUILD)/menu.o $(BUILD)/menu-draw.o $(BUILD)/widgets.o $(BUILD)/widgets-draw.o
$(BUILD)/test-menu: test-menu.c sdk/menu.c sdk/menu.h sdk/protocol.h sdk/stopwatch.h ../desktop-style.h | $(BUILD)
	$(CC) -Wall -Wextra -Werror -fsanitize=address,undefined test-menu.c sdk/menu.c -o $@
test: test-menu-run
test-menu-run: $(BUILD)/test-menu
	$(BUILD)/test-menu
.PHONY: test-menu-run


$(BUILD)/calendar.app.o: sdk/calendar.h sdk/menu.h $(UI_HEADERS)
$(BUILD)/calendar.elf: $(BUILD)/io.sdk.o $(BUILD)/libc.sdk.o $(BUILD)/calendar.app.o $(BUILD)/sdk.o $(BUILD)/i18n.o $(BUILD)/menu.o $(BUILD)/menu-draw.o $(BUILD)/widgets.o $(BUILD)/widgets-draw.o $(BUILD)/crt.o $(K32)/sdk/app.ld
	$(LINK_CLIENT) $(filter %.o,$^) -o $@
$(BUILD)/KGCAL.EXE: $(BUILD)/calendar.elf $(K32)/package.py
	python3 $(K32)/package.py $< $@ --abi 257 --features 295 --client --compact --heap-budget 65536
all: $(BUILD)/KGCAL.EXE

$(BUILD)/files-manager.app.o $(BUILD)/settings.app.o: $(UI_HEADERS) $(K32)/io.h
$(BUILD)/fs.sdk.o: $(K32)/sdk/fs.c $(K32)/sdk/fs.h $(K32)/io.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -m32 -c $< -o $@
$(BUILD)/boot-settings.o: $(K32)/boot-settings.c $(K32)/boot-settings.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -m32 -c $< -o $@
$(BUILD)/calculator.elf $(BUILD)/clock.elf $(BUILD)/calendar.elf $(BUILD)/files.elf $(BUILD)/editor.elf $(BUILD)/image.elf $(BUILD)/words.elf: $(BUILD)/widget-layout.o
$(BUILD)/widget-layout.o: sdk/layout.c sdk/widgets.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -m32 -c $< -o $@
$(BUILD)/settings.elf: $(BUILD)/widget-layout.o $(BUILD)/settings.app.o $(BUILD)/boot-settings.o $(BUILD)/fs.sdk.o $(BUILD)/io.sdk.o $(BUILD)/libc.sdk.o $(BUILD)/sdk.o $(BUILD)/i18n.o $(BUILD)/menu.o $(BUILD)/menu-draw.o $(BUILD)/widgets.o $(BUILD)/widgets-draw.o $(BUILD)/crt.o $(K32)/sdk/app.ld
	$(LINK_CLIENT) $(filter %.o,$^) -o $@
$(BUILD)/KGSET.EXE: $(BUILD)/settings.elf $(K32)/package.py
	python3 $(K32)/package.py $< $@ --abi 257 --features 295 --client --compact --heap-budget 65536
all: $(BUILD)/KGSET.EXE

$(BUILD)/settings.app.o $(BUILD)/test-settings: apps/dos-settings.h ../k386/profile.h
$(BUILD)/test-settings: test-settings.c $(K32)/boot-settings.c $(K32)/boot-settings.h | $(BUILD)
	$(CC) -Wall -Wextra -Werror test-settings.c $(K32)/boot-settings.c -o $@
test: settings-test
$(BUILD)/test-wallpaper: test-wallpaper.c desktop/state-policy.h desktop/wallpaper.inc sdk/bitmap.c sdk/bitmap.h sdk/preferences.h | $(BUILD)
	$(CC) -Wall -Wextra -Werror -fsanitize=address,undefined test-wallpaper.c sdk/bitmap.c -o $@
$(BUILD)/test-preferences: test-preferences.c sdk/preferences.c sdk/preferences.h | $(BUILD)
	$(CC) -DK32_EXTENDED_SDK_H -Wall -Wextra -Werror test-preferences.c sdk/preferences.c -o $@
settings-test: $(BUILD)/test-settings $(BUILD)/test-wallpaper $(BUILD)/test-preferences
	$(BUILD)/test-preferences
	$(BUILD)/test-settings
	$(BUILD)/test-wallpaper
.PHONY: settings-test

$(BUILD)/settings.app.o $(BUILD)/editor.app.o $(BUILD)/words.app.o: sdk/preferences.h
$(BUILD)/preferences.o: sdk/preferences.c sdk/preferences.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -m32 -c $< -o $@
$(BUILD)/desktop.elf: $(BUILD)/io.sdk.o $(BUILD)/preferences.o $(BUILD)/bitmap.o
$(BUILD)/editor.elf $(BUILD)/settings.elf $(BUILD)/words.elf: $(BUILD)/preferences.o
$(BUILD)/editor.elf $(BUILD)/image.elf: $(BUILD)/fs.sdk.o

$(BUILD)/layout.o: layout.c layout.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -m32 -c $< -o $@
$(BUILD)/desktop.elf: $(BUILD)/layout.o

$(addprefix $(BUILD)/,driver.o clients.o client-policy.o sessions.o loader.broker.o elf.broker.o services.broker.o services-dos.broker.o hardware.o memory.o cirrus.o dos.o core.o client.o verified-disk.o image-clipboard.native.o proof.o document.o surface.native.o video-policy.o): Makefile

$(BUILD)/window-ui.o: sdk/window-ui.c sdk/window-ui.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -m32 -c $< -o $@
$(BUILD)/editor.elf $(BUILD)/image.elf: $(BUILD)/window-ui.o

$(BUILD)/window-test.elf: $(BUILD)/window-test.app.o $(BUILD)/sdk.o $(BUILD)/crt.o $(BUILD)/i18n.o $(BUILD)/menu.o $(BUILD)/menu-draw.o $(BUILD)/widgets.o $(BUILD)/widgets-draw.o $(K32)/sdk/app.ld
	$(LINK_CLIENT) $(filter %.o,$^) -o $@
$(BUILD)/KGWTEST.EXE: $(BUILD)/window-test.elf $(K32)/package.py
	python3 $(K32)/package.py $< $@ --abi 257 --features 39 --client --compact --heap-budget 65536
all: $(BUILD)/KGWTEST.EXE

$(BUILD)/test-draw-v2: test-draw-v2.c draw-v2.c draw-v2.h sdk/protocol.h sdk/text.h | $(BUILD)
	$(CC) -Wall -Wextra -Werror -fsanitize=address,undefined test-draw-v2.c draw-v2.c -o $@
test-draw-v2-run: $(BUILD)/test-draw-v2
	$(BUILD)/test-draw-v2
test: test-draw-v2-run
.PHONY: test-draw-v2-run
