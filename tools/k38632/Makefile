BUILD ?= build
all: $(BUILD)/K32CPU.COM $(BUILD)/K32MEM.EXE $(BUILD)/K32RUN.EXE apps
$(BUILD):
	mkdir -p $@
$(BUILD)/probe.o: probe.S | $(BUILD)
	as --32 $< -o $@
$(BUILD)/probe.elf: $(BUILD)/probe.o probe.ld
	ld -m elf_i386 -T probe.ld $< -o $@
$(BUILD)/K32CPU.COM: $(BUILD)/probe.elf
	objcopy -O binary $< $@
.PHONY: all
$(BUILD)/runtime.o: runtime.S memory-app.S | $(BUILD)
	as --32 $< -o $@
$(BUILD)/runtime.elf: $(BUILD)/runtime.o runtime.ld
	ld -m elf_i386 -T runtime.ld $< -o $@
$(BUILD)/K32MEM.EXE: $(BUILD)/runtime.elf ../mz/build.py
	python3 ../mz/build.py $< $@
$(BUILD)/test-host-bank: test-host-bank.c host-bank.c host.h ../k386/extended.h ../k386/resources.h | $(BUILD)
	$(CC) -Wall -Wextra -Werror -DK32_HOST -ffunction-sections -Wl,--gc-sections test-host-bank.c host-bank.c -o $@
test: all $(BUILD)/test-resources4 $(BUILD)/test-host-bank
	$(BUILD)/test-host-bank
	$(BUILD)/test-resources4
	python3 test_probe.py
	python3 test_runtime.py
	python3 test_elf.py
	python3 test_services.py
	$(MAKE) $(BUILD)/test-workspace
	$(BUILD)/test-workspace
	$(MAKE) $(BUILD)/test-libc
	$(BUILD)/test-libc
	$(MAKE) -C ../k32io test
	$(MAKE) -C ../kproc test
$(BUILD)/test-libc: test-libc.c sdk/libc.c sdk/libc.h | $(BUILD)
	$(CC) -Wall -Wextra -Werror -DK32_LIBC_TEST -fsanitize=address,undefined test-libc.c sdk/libc.c -o $@
$(BUILD)/test-workspace: test-workspace.c workspace.c workspace.h services.c services.h ../filer/sjis.h | $(BUILD)
	$(CC) -Wall -Wextra -Werror -fsanitize=address,undefined test-workspace.c workspace.c services.c -o $@
.PHONY: test
CFLAGS = -march=i386 -Os -ffreestanding -fno-pie -fno-pic -fno-stack-protector -fno-asynchronous-unwind-tables -fno-builtin -ffunction-sections -fdata-sections -msoft-float -mno-sse -mno-mmx -Wall -Wextra -Werror
$(BUILD)/run.o: runtime.S | $(BUILD)
	as --32 --defsym LOADER=1 $< -o $@
$(BUILD)/loader.o: loader.c elf.h services.h | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -Oz -mregparm=3 -c $< -o $@
$(BUILD)/services.o: services.c services.h elf.h | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -Oz -mregparm=3 -c $< -o $@
$(BUILD)/services-dos.o: services-dos.c services.h elf.h | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -Oz -mregparm=3 -c $< -o $@
$(BUILD)/elf.o: elf.c elf.h | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -Oz -mregparm=3 -c $< -o $@
$(BUILD)/libmemory.o: ../window/memory.c Makefile | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -Oz -mregparm=3 -DK32_FAST_RAM -c $< -o $@
$(BUILD)/verified-disk.o: ../filer/verified-disk.c ../filer/verified-disk.h | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -Oz -mregparm=3 -ffunction-sections -fdata-sections -c $< -o $@
$(BUILD)/run.elf: $(BUILD)/verified-disk.o $(BUILD)/run.o $(BUILD)/loader.o $(BUILD)/elf.o $(BUILD)/services.o $(BUILD)/services-dos.o $(BUILD)/libmemory.o runtime.ld
	ld -m elf_i386 -T runtime.ld $(filter %.o,$^) -o $@
$(BUILD)/K32RUN.EXE: $(BUILD)/run.elf ../mz/build.py
	python3 ../mz/build.py $< $@
$(BUILD)/crt0.o: sdk/crt0.S | $(BUILD)
	as --32 $< -o $@
$(BUILD)/wide.o: apps/wide.S | $(BUILD)
	as --32 $< -o $@
$(BUILD)/%.app.o: apps/%.c sdk/k32.h | $(BUILD)
	$(CC) -m32 $(CFLAGS) -Isdk -c $< -o $@
$(BUILD)/%.app.elf: $(BUILD)/%.app.o $(BUILD)/crt0.o sdk/app.ld
	ld -m elf_i386 -T sdk/app.ld $(filter %.o,$^) -o $@
$(BUILD)/memory.app.elf: $(BUILD)/memory.app.o $(BUILD)/crt0.o $(BUILD)/wide.o sdk/app.ld
	ld -m elf_i386 -T sdk/app.ld $(filter %.o,$^) -o $@
$(BUILD)/HELLO32.EXE: $(BUILD)/hello.app.elf package.py
	python3 package.py $< $@
$(BUILD)/MEM32.EXE: $(BUILD)/memory.app.elf package.py
	python3 package.py $< $@
$(BUILD)/SPIN32.EXE: $(BUILD)/spin.app.elf package.py
	python3 package.py $< $@
$(BUILD)/BADPTR32.EXE: $(BUILD)/badptr.app.elf package.py
	python3 package.py $< $@
$(BUILD)/FAULT32.EXE: $(BUILD)/fault.app.elf package.py
	python3 package.py $< $@
apps: $(BUILD)/HELLO32.EXE $(BUILD)/MEM32.EXE $(BUILD)/SPIN32.EXE $(BUILD)/BADPTR32.EXE $(BUILD)/FAULT32.EXE
.PHONY: apps
$(BUILD)/invalid.stamp: $(BUILD)/HELLO32.EXE make-invalid.py
	python3 make-invalid.py $(BUILD)
	touch $@
apps: $(BUILD)/invalid.stamp

$(BUILD)/crt1.o: sdk/crt1.S | $(BUILD)
	as --32 $< -o $@
$(BUILD)/%.ext.o: apps/%.c sdk/k32.h sdk/k32x.h | $(BUILD)
	$(CC) -m32 $(CFLAGS) -Isdk -c $< -o $@
$(BUILD)/%.ext.elf: $(BUILD)/%.ext.o $(BUILD)/crt1.o sdk/app.ld
	ld -m elf_i386 -T sdk/app.ld $(filter %.o,$^) -o $@
$(BUILD)/ARGS32.EXE: $(BUILD)/arguments.ext.elf package.py
	python3 package.py $< $@ --abi 257 --features 15
apps: $(BUILD)/ARGS32.EXE
$(BUILD)/HEAP32.EXE: $(BUILD)/heap.ext.elf package.py
	python3 package.py $< $@ --abi 257 --features 15
apps: $(BUILD)/HEAP32.EXE
$(BUILD)/INPUT32.EXE: $(BUILD)/input.ext.elf package.py
	python3 package.py $< $@ --abi 257 --features 15
apps: $(BUILD)/INPUT32.EXE
$(BUILD)/FILE32.EXE: $(BUILD)/file.ext.elf package.py
	python3 package.py $< $@ --abi 257 --features 15
apps: $(BUILD)/FILE32.EXE
$(BUILD)/VIEW32.EXE: $(BUILD)/view.ext.elf package.py
	python3 package.py $< $@ --abi 257 --features 15
apps: $(BUILD)/VIEW32.EXE

$(BUILD)/host-run.o: runtime.S host-entry.S host-engine.S | $(BUILD)
	as --32 --defsym LOADER=1 --defsym HOST=1 $< -o $@
$(BUILD)/%.host.o: %.c services.h elf.h host.h | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -Oz -mregparm=3 -DK32_HOST -c $< -o $@
$(BUILD)/host.elf: $(BUILD)/verified-disk.o $(BUILD)/workspace.host.o $(BUILD)/manager.host.o $(BUILD)/host-resources.o $(BUILD)/host-report.o $(BUILD)/host-run.o $(BUILD)/host.host.o $(BUILD)/loader.host.o $(BUILD)/elf.host.o $(BUILD)/services.host.o $(BUILD)/services-dos.host.o $(BUILD)/libmemory.o host.ld
	ld -m elf_i386 --gc-sections -T host.ld $(filter %.o,$^) -o $@
$(BUILD)/K32HOST.EXE: $(BUILD)/host.elf ../mz/build.py Makefile
	python3 ../mz/build.py --desktop-app "PM32 resident service" $< $@
all: $(BUILD)/K32HOST.EXE
$(BUILD)/mix.o: mix.c host.h ../window/k386_client.h | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -Oz -mregparm=3 -DDOS -c $< -o $@
$(BUILD)/mix-client.o: ../window/k386_client.c | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -Oz -mregparm=3 -DDOS -c $< -o $@
$(BUILD)/mix-dos.o: ../filer/dos.c | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -Oz -mregparm=3 -DDOS -DPC98 -c $< -o $@
$(BUILD)/mix-start.o: ../filer/start.s | $(BUILD)
	as --32 $< -o $@
$(BUILD)/mix-core.o: ../filer/core.c | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -Oz -mregparm=3 -DDOS -c $< -o $@
$(BUILD)/mix.elf: $(BUILD)/mix.o $(BUILD)/mix-client.o $(BUILD)/mix-dos.o $(BUILD)/mix-start.o $(BUILD)/mix-core.o $(BUILD)/libmemory.o ../filer/com.ld
	ld -m elf_i386 --gc-sections -T ../filer/com.ld $(filter %.o,$^) -o $@
$(BUILD)/K32MIX.COM: $(BUILD)/mix.elf
	objcopy -O binary $< $@
all: $(BUILD)/K32MIX.COM

$(BUILD)/host-resources.o: ../k386/resources.c ../k386/resources.h | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -Oz -mregparm=3 -DK32_HOST -c $< -o $@
$(BUILD)/host-report.o: ../k386/report.c ../k386/resources.h | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -Oz -mregparm=3 -DK32_HOST -c $< -o $@
$(BUILD)/host.host.o $(BUILD)/manager.host.o: manager.h
$(BUILD)/host.host.o $(BUILD)/manager.host.o $(BUILD)/host-bank.host.o $(BUILD)/host-resources.o $(BUILD)/host-report.o $(BUILD)/test-resources4: ../k386/extended.h
$(BUILD)/COUNT32.EXE: $(BUILD)/count.ext.elf package.py
	python3 package.py $< $@ --abi 257 --features 15
apps: $(BUILD)/COUNT32.EXE

$(BUILD)/XARRAY32.EXE: $(BUILD)/xarray.ext.elf package.py
	python3 package.py $< $@ --abi 257 --features 7
apps: $(BUILD)/XARRAY32.EXE

$(BUILD)/libc.app.o: sdk/libc.c sdk/libc.h sdk/k32x.h | $(BUILD)
	$(CC) -m32 $(CFLAGS) -g -c $< -o $@
$(BUILD)/practical.ext.o: apps/practical.c sdk/libc.h
	$(CC) -m32 $(CFLAGS) -g -Isdk -c $< -o $@
$(BUILD)/io.app.o: sdk/io.c sdk/io.h sdk/libc.h io.h | $(BUILD)
	$(CC) -m32 $(CFLAGS) -g -c $< -o $@
$(BUILD)/practical.ext.elf: $(BUILD)/practical.ext.o $(BUILD)/io-demo.ext.o $(BUILD)/io.app.o $(BUILD)/libc.app.o $(BUILD)/crt1.o sdk/app.ld
	ld -m elf_i386 -T sdk/app.ld $(filter %.o,$^) -o $@
$(BUILD)/PRACT32.EXE: $(BUILD)/practical.ext.elf package.py
	python3 package.py $< $@ --abi 258 --features 271 --compact --stack-bytes 65536 --min-heap 1048576 --debug-map $(BUILD)/PRACT32.debug.json
apps: $(BUILD)/PRACT32.EXE

$(BUILD)/host.host.o $(BUILD)/services-dos.host.o $(BUILD)/services-dos.o: ../kgui32/sdk/protocol.h
$(BUILD)/workspace.host.o $(BUILD)/services-dos.host.o: workspace.h
$(BUILD)/services-dos.host.o $(BUILD)/services-dos.o: io.h
all:
	$(MAKE) -C ../k32io all
	$(MAKE) -C ../kproc all

$(BUILD)/bank.host.o: ../k386/bank.c ../k386/bank.h | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -Oz -mregparm=3 -DK32_HOST -c $< -o $@
$(BUILD)/host-resources.o $(BUILD)/test-resources4: host.h
$(BUILD)/host.host.o $(BUILD)/manager.host.o $(BUILD)/host-bank.host.o: ../k386/resources.h
$(BUILD)/host.elf: $(BUILD)/bank.host.o $(BUILD)/host-bank.host.o

$(BUILD)/test-resources4: resources4-test.c ../k386/resources.c ../k386/resources.h | $(BUILD)
	$(CC) -Wall -Wextra -Werror -DK32_HOST resources4-test.c ../k386/resources.c -o $@

$(BUILD)/services-dos.host.o $(BUILD)/services-dos.o: ../kproc/process.h

# Keep the i386 process tools compact on the complete floppy. The SDK
# objects also accept 4-byte stack alignment from these freestanding apps.
PROCESS_OBJS = shell.ext shell-parse.app process-test.ext io.app libc.app
$(addprefix $(BUILD)/,$(addsuffix .o,$(PROCESS_OBJS))): private CFLAGS += -Oz -fomit-frame-pointer -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2
$(addprefix $(BUILD)/,$(addsuffix .o,$(PROCESS_OBJS))): Makefile
# Keep the bundled pipeline utility within three 1 KiB FD clusters.
$(BUILD)/tool.ext.o: private CFLAGS += -Oz -fomit-frame-pointer
$(BUILD)/tool.ext.o: Makefile
$(BUILD)/tool.ext.elf: $(BUILD)/tool.ext.o $(BUILD)/io.app.o $(BUILD)/libc.app.o $(BUILD)/crt1.o sdk/app.ld
	ld -m elf_i386 --gc-sections -T sdk/app.ld $(filter %.o,$^) -o $@
# A pipeline retains all blocking stages. Back only their reachable heap,
# leaving the loader to account for code, static buffers and stacks.
$(BUILD)/KTOOL32.EXE: $(BUILD)/tool.ext.elf package.py Makefile
	python3 package.py $< $@ --abi 258 --features 783 --process --compact --stack-bytes 16384 --heap-budget 65536
$(BUILD)/process-test.ext.elf: $(BUILD)/process-test.ext.o $(BUILD)/io.app.o $(BUILD)/libc.app.o $(BUILD)/crt1.o sdk/app.ld
	ld -m elf_i386 --gc-sections -T sdk/app.ld $(filter %.o,$^) -o $@
$(BUILD)/PROCTEST.EXE: $(BUILD)/process-test.ext.elf package.py Makefile
	python3 package.py $< $@ --abi 258 --features 783 --process --compact --stack-bytes 16384 --heap-budget 65536
apps: $(BUILD)/KTOOL32.EXE $(BUILD)/PROCTEST.EXE
$(BUILD)/tool.ext.o $(BUILD)/process-test.ext.o $(BUILD)/io.app.o: sdk/process.h ../kproc/process.h

$(BUILD)/shell-parse.app.o: ../kproc/shell.c ../kproc/shell.h | $(BUILD)
	$(CC) -m32 $(CFLAGS) -c $< -o $@
$(BUILD)/shell-fs.o: sdk/fs.c sdk/fs.h sdk/io.h io.h | $(BUILD)
	$(CC) -m32 $(CFLAGS) -Oz -fomit-frame-pointer -c $< -o $@
$(BUILD)/shell.ext.o: apps/work.inc sdk/fs.h
$(BUILD)/shell.ext.elf: $(BUILD)/shell.ext.o $(BUILD)/shell-fs.o $(BUILD)/shell-parse.app.o $(BUILD)/io.app.o $(BUILD)/libc.app.o $(BUILD)/crt1.o sdk/app.ld
	ld -m elf_i386 --gc-sections -T sdk/app.ld $(filter %.o,$^) -o $@
$(BUILD)/KSH32.EXE: $(BUILD)/shell.ext.elf package.py Makefile
	python3 package.py $< $@ --abi 258 --features 783 --process --compact --stack-bytes 16384 --heap-budget 65536 --min-heap 65536
apps: $(BUILD)/KSH32.EXE
$(BUILD)/shell.ext.o: sdk/process.h sdk/io.h sdk/libc.h ../kproc/shell.h ../kproc/process.h

$(BUILD)/process-run.o: process-run.c ../window/k386_client.h | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -Oz -mregparm=3 -DDOS -c $< -o $@
$(BUILD)/process-run.elf: $(BUILD)/process-run.o $(BUILD)/mix-client.o $(BUILD)/mix-dos.o $(BUILD)/mix-start.o $(BUILD)/mix-core.o $(BUILD)/libmemory.o ../filer/com.ld
	ld -m elf_i386 --gc-sections -T ../filer/com.ld $(filter %.o,$^) -o $@
$(BUILD)/KPRUN.COM: $(BUILD)/process-run.elf
	objcopy -O binary $< $@
all: $(BUILD)/KPRUN.COM
