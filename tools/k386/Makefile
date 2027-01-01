BUILD ?= build
all: $(BUILD)/K386CPU.COM
$(BUILD)/text.o: text.c text.h ../filer/sjis.h | $(BUILD)
	$(CC) -m32 $(CFLAGS) -c $< -o $@
# Optimize real mode together. PM32 engine and text must retain their own
# instruction mode. Fat objects also support the other direct ld links.
REAL_OBJECTS = video zero verified-disk drives monitor runtime loader backing arena memory dos core resources report app xmem bank extended
$(addprefix $(BUILD)/,$(addsuffix .o,$(REAL_OBJECTS))): private CFLAGS += -flto -ffat-lto-objects
$(addprefix $(BUILD)/,$(addsuffix .o,$(REAL_OBJECTS))): Makefile
$(BUILD)/monitor.elf: CFLAGS += -fomit-frame-pointer -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2
$(BUILD)/monitor.elf: $(BUILD)/text.o
$(BUILD)/runtime.o $(BUILD)/engine.o: text.h
$(BUILD)/text-test: text_test.c text.c text.h ../filer/sjis.h | $(BUILD)
	$(CC) -Wall -Wextra -Werror -fsanitize=address,undefined text_test.c text.c -o $@
test: test-text-run
test-text-run: $(BUILD)/text-test
	$(BUILD)/text-test
.PHONY: test-text-run
all: $(BUILD)/TERM98.COM
$(BUILD)/TERM98.COM: $(BUILD)/terminal.sample.o com.ld
	ld -m elf_i386 -T com.ld $< -o $(BUILD)/terminal.elf
	objcopy -O binary $(BUILD)/terminal.elf $@
$(BUILD):
	mkdir -p $@
$(BUILD)/probe.o: probe.S | $(BUILD)
	as --32 $< -o $@
$(BUILD)/probe.elf: $(BUILD)/probe.o probe.ld
	ld -m elf_i386 -T probe.ld $< -o $@
$(BUILD)/K386CPU.COM: $(BUILD)/probe.elf
	objcopy -O binary $< $@
.PHONY: all
CFLAGS = -march=i386 -Oz -mregparm=3 -ffreestanding -fno-pie -fno-stack-protector -fno-asynchronous-unwind-tables -fno-builtin -ffunction-sections -fdata-sections -Wall -Wextra -Werror
all: $(BUILD)/K386.EXE
$(BUILD)/monitor.o: monitor.c abi.h runtime.h resources.h extended.h | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -DDOS -c $< -o $@
$(BUILD)/engine.o: engine.c abi.h runtime.h backing.h arena.h | $(BUILD)
	$(CC) -m32 $(CFLAGS) -c $< -o $@
$(BUILD)/transition.o: monitor.S guest-memory.inc | $(BUILD)
	as --32 $< -o $@
$(BUILD)/memory.o: ../window/memory.c | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -DDOS -c $< -o $@
$(BUILD)/dos.o: ../filer/dos.c | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -DDOS -DPC98 -c $< -o $@
$(BUILD)/runtime.o: runtime.c abi.h runtime.h loader.h arena.h backing.h | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -DDOS -c $< -o $@
$(BUILD)/loader.o: loader.c loader.h abi.h | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -c $< -o $@
$(BUILD)/resources.o: resources.c resources.h abi.h | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -c $< -o $@
$(BUILD)/report.o: report.c resources.h abi.h | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -c $< -o $@
$(BUILD)/verified-disk.o: ../filer/verified-disk.c ../filer/verified-disk.h | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -DDOS -c $< -o $@
$(BUILD)/drives.o: drives.c drives.h | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -DDOS -c $< -o $@
$(BUILD)/zero.o: zero.c backing.h | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -DDOS -c $< -o $@
$(BUILD)/monitor.elf: $(BUILD)/video.o $(BUILD)/zero.o $(BUILD)/verified-disk.o $(BUILD)/drives.o $(BUILD)/transition.o $(BUILD)/monitor.o $(BUILD)/runtime.o $(BUILD)/loader.o $(BUILD)/backing.o $(BUILD)/arena.o $(BUILD)/engine.o $(BUILD)/memory.o $(BUILD)/dos.o $(BUILD)/core.o $(BUILD)/resources.o $(BUILD)/report.o monitor.ld
	$(CC) -flto -m16 -march=i386 -mregparm=3 -Oz -nostdlib -no-pie -Wl,--build-id=none,--gc-sections,-T,monitor.ld,-Map,$(BUILD)/monitor.map $(filter %.o,$^) -o $@
$(BUILD)/K386.EXE: $(BUILD)/monitor.elf ../mz/build.py
	python3 ../mz/build.py $< $@
all: $(BUILD)/COUNTER.COM $(BUILD)/ECHO.COM $(BUILD)/FAULT.COM
$(BUILD)/%.sample.o: %.S | $(BUILD)
	as --32 $< -o $@
$(BUILD)/COUNTER.COM: $(BUILD)/counter.sample.o com.ld
	ld -m elf_i386 -T com.ld $< -o $(BUILD)/counter.elf
	objcopy -O binary $(BUILD)/counter.elf $@
$(BUILD)/ECHO.COM: $(BUILD)/echo.sample.o com.ld
	ld -m elf_i386 -T com.ld $< -o $(BUILD)/echo.elf
	objcopy -O binary $(BUILD)/echo.elf $@
$(BUILD)/FAULT.COM: $(BUILD)/fault.sample.o com.ld
	ld -m elf_i386 -T com.ld $< -o $(BUILD)/fault.elf
	objcopy -O binary $(BUILD)/fault.elf $@
all: $(BUILD)/K386TEST.COM
$(BUILD)/check.o: check.c abi.h | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -DDOS -c $< -o $@
$(BUILD)/start.o: ../filer/start.s | $(BUILD)
	as --32 $< -o $@
$(BUILD)/check.elf: $(BUILD)/check.o $(BUILD)/start.o $(BUILD)/memory.o $(BUILD)/dos.o $(BUILD)/core.o ../filer/com.ld
	ld -m elf_i386 --gc-sections -T ../filer/com.ld $(filter %.o,$^) -o $@
$(BUILD)/K386TEST.COM: $(BUILD)/check.elf
	objcopy -O binary $< $@

$(BUILD)/core.o: ../filer/core.c | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -DDOS -c $< -o $@
all: $(BUILD)/KFILE.COM
$(BUILD)/KFILE.COM: $(BUILD)/filecheck.sample.o com.ld
	ld -m elf_i386 -T com.ld $< -o $(BUILD)/filecheck.elf
	objcopy -O binary $(BUILD)/filecheck.elf $@
all: $(BUILD)/PORT.COM
$(BUILD)/PORT.COM: $(BUILD)/port.sample.o com.ld
	ld -m elf_i386 -T com.ld $< -o $(BUILD)/port.elf
	objcopy -O binary $(BUILD)/port.elf $@
all: $(BUILD)/DF.COM
$(BUILD)/DF.COM: $(BUILD)/direction.sample.o com.ld
	ld -m elf_i386 -T com.ld $< -o $(BUILD)/direction.elf
	objcopy -O binary $(BUILD)/direction.elf $@
all: $(BUILD)/FPU.COM
$(BUILD)/FPU.COM: $(BUILD)/fpu.sample.o com.ld
	ld -m elf_i386 -T com.ld $< -o $(BUILD)/fpu.elf
	objcopy -O binary $(BUILD)/fpu.elf $@

$(BUILD)/loader-test: loader_test.c loader.c loader.h abi.h | $(BUILD)
	$(CC) -O2 -Wall -Wextra -Werror loader_test.c loader.c -o $@
$(BUILD)/resources-test: resources_test.c resources.c resources.h abi.h | $(BUILD)
	$(CC) -O2 -Wall -Wextra -Werror resources_test.c resources.c -o $@
test: $(BUILD)/loader-test $(BUILD)/arena-test $(BUILD)/resources-test $(BUILD)/xmem-test $(BUILD)/drives-test $(BUILD)/zero-test
	$(BUILD)/loader-test
	$(BUILD)/arena-test
	$(BUILD)/resources-test
	$(BUILD)/xmem-test
	$(BUILD)/drives-test
	$(BUILD)/zero-test
.PHONY: test

all: $(BUILD)/INTWAIT.COM $(BUILD)/KRESCHK.COM
$(BUILD)/INTWAIT.COM: $(BUILD)/interrupt.sample.o com.ld
	ld -m elf_i386 -T com.ld $< -o $(BUILD)/interrupt.elf
	objcopy -O binary $(BUILD)/interrupt.elf $@
$(BUILD)/resourcecheck.o: resourcecheck.c resources.h abi.h ../window/k386_client.h | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -DDOS -c $< -o $@
$(BUILD)/resource-client.o: ../window/k386_client.c ../window/k386_client.h resources.h abi.h | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -DDOS -c $< -o $@
$(BUILD)/resourcecheck.elf: $(BUILD)/resourcecheck.o $(BUILD)/resource-client.o $(BUILD)/start.o $(BUILD)/memory.o $(BUILD)/dos.o $(BUILD)/core.o ../filer/com.ld
	ld -m elf_i386 --gc-sections -T ../filer/com.ld $(filter %.o,$^) -o $@
$(BUILD)/KRESCHK.COM: $(BUILD)/resourcecheck.elf
	objcopy -O binary $< $@
all: $(BUILD)/KSH.COM
# Keep the shell and DOS wrappers compact on the complete GUI floppy.
$(BUILD)/shell.o $(BUILD)/app-dos.o: private CFLAGS += -fomit-frame-pointer
$(BUILD)/shell.o $(BUILD)/app-dos.o: Makefile
$(BUILD)/shell.o: shell.c ../filer/filer.h | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -DDOS -c $< -o $@
$(BUILD)/shell.elf: $(BUILD)/shell.o $(BUILD)/start.o $(BUILD)/dos.o $(BUILD)/core.o ../filer/com.ld
	ld -m elf_i386 --gc-sections -T ../filer/com.ld $(filter %.o,$^) -o $@
$(BUILD)/KSH.COM: $(BUILD)/shell.elf
	objcopy -O binary $(BUILD)/shell.elf $@
all: $(BUILD)/MZTEST.EXE $(BUILD)/FLAGS.COM
$(BUILD)/MZTEST.EXE: $(BUILD)/mz.sample.o mz.ld
	ld -m elf_i386 -T mz.ld $< -o $(BUILD)/mz.elf
	objcopy -O binary $(BUILD)/mz.elf $@
$(BUILD)/FLAGS.COM: $(BUILD)/flags.sample.o com.ld
	ld -m elf_i386 -T com.ld $< -o $(BUILD)/flags.elf
	objcopy -O binary $(BUILD)/flags.elf $@
all: $(BUILD)/DTA.COM
$(BUILD)/DTA.COM: $(BUILD)/dta.sample.o com.ld
	ld -m elf_i386 -T com.ld $< -o $(BUILD)/dta.elf
	objcopy -O binary $(BUILD)/dta.elf $@
all: $(BUILD)/KEYCHK.COM
$(BUILD)/KEYCHK.COM: $(BUILD)/keycheck.sample.o com.ld
	ld -m elf_i386 -T com.ld $< -o $(BUILD)/keycheck.elf
	objcopy -O binary $(BUILD)/keycheck.elf $@

$(BUILD)/backing.o: backing.c backing.h abi.h | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -c $< -o $@
$(BUILD)/arena.o: arena.c arena.h abi.h | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -c $< -o $@
$(BUILD)/arena-test: arena.c arena_test.c arena.h abi.h | $(BUILD)
	$(CC) -O2 -Wall -Wextra -Werror arena.c arena_test.c -o $@

all: $(BUILD)/TIMER.COM $(BUILD)/MEMORY.COM
$(BUILD)/TIMER.COM: $(BUILD)/timer.sample.o com.ld
	ld -m elf_i386 -T com.ld $< -o $(BUILD)/timer.elf
	objcopy -O binary $(BUILD)/timer.elf $@
$(BUILD)/MEMORY.COM: $(BUILD)/memorycheck.sample.o com.ld
	ld -m elf_i386 -T com.ld $< -o $(BUILD)/memorycheck.elf
	objcopy -O binary $(BUILD)/memorycheck.elf $@
all: $(BUILD)/PROCESS.COM
$(BUILD)/PROCESS.COM: $(BUILD)/processcheck.sample.o com.ld
	ld -m elf_i386 -T com.ld $< -o $(BUILD)/processcheck.elf
	objcopy -O binary $(BUILD)/processcheck.elf $@
all: $(BUILD)/BADTIMER.COM
$(BUILD)/BADTIMER.COM: $(BUILD)/badtimer.sample.o com.ld
	ld -m elf_i386 -T com.ld $< -o $(BUILD)/badtimer.elf
	objcopy -O binary $(BUILD)/badtimer.elf $@
all: $(BUILD)/ROMWRITE.COM
$(BUILD)/ROMWRITE.COM: $(BUILD)/romwrite.sample.o com.ld
	ld -m elf_i386 -T com.ld $< -o $(BUILD)/romwrite.elf
	objcopy -O binary $(BUILD)/romwrite.elf $@

# KDESK/386 application SDK: real MZ modules, separate PSP and explicit stack.
# COM outputs above remain build-only compatibility fixtures.
APP_SAMPLES = COUNTER ECHO FAULT KFILE PORT DF FPU FLAGS DTA KEYCHK TIMER MEMORY PROCESS BADTIMER ROMWRITE INTWAIT CASE
all: $(addprefix $(BUILD)/,$(addsuffix .EXE,$(APP_SAMPLES))) $(BUILD)/KSH.EXE $(BUILD)/KHELLO.EXE
$(BUILD)/app-start.o: app-start.S | $(BUILD)
	$(CC) -m16 -c -x assembler-with-cpp $< -o $@
$(BUILD)/app-c-start.o: app-start.S | $(BUILD)
	$(CC) -m16 -DKAPP_C -c -x assembler-with-cpp $< -o $@
$(BUILD)/app-dos.o: ../filer/dos.c | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -DDOS -DPC98 -DDOS_MZ -c $< -o $@
$(BUILD)/app.o: app.c app.h | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -c $< -o $@
$(BUILD)/monitor.elf: $(BUILD)/app.o
$(BUILD)/%.app.o: %.S | $(BUILD)
	as --32 --defsym K386_APP=1 $< -o $@
	objcopy --redefine-sym _start=app_main $@
define app_rule
$(BUILD)/$(1).app.elf: $(BUILD)/$(2).app.o $(BUILD)/app-start.o app.ld
	ld -m elf_i386 --defsym __kapp_sample=1 -T app.ld $$(filter %.o,$$^) -o $$@
$(BUILD)/$(1).EXE: $(BUILD)/$(1).app.elf ../mz/build.py
	python3 ../mz/build.py --k386-app '$(3)' $$< $$@
endef
$(eval $(call app_rule,COUNTER,counter,Background counter))
$(eval $(call app_rule,ECHO,echo,Keyboard echo))
$(eval $(call app_rule,FAULT,fault,Memory protection check))
$(eval $(call app_rule,KFILE,filecheck,Read-only file check))
$(eval $(call app_rule,PORT,port,Port protection check))
$(eval $(call app_rule,DF,direction,Direction flag check))
$(eval $(call app_rule,FPU,fpu,FPU protection check))
$(eval $(call app_rule,FLAGS,flags,Virtual flags check))
$(eval $(call app_rule,DTA,dta,Directory search check))
$(eval $(call app_rule,KEYCHK,keycheck,Keyboard BIOS check))
$(eval $(call app_rule,TIMER,timer,PC-98 timer check))
$(eval $(call app_rule,MEMORY,memorycheck,Private memory check))
$(eval $(call app_rule,PROCESS,processcheck,Nested process check))
$(eval $(call app_rule,BADTIMER,badtimer,Timer protection check))
$(eval $(call app_rule,ROMWRITE,romwrite,ROM protection check))
$(eval $(call app_rule,INTWAIT,interrupt,Process interruption check))
$(eval $(call app_rule,CASE,casecheck,Case mapping check))
$(BUILD)/shell.app.elf: $(BUILD)/shell.o $(BUILD)/app-c-start.o $(BUILD)/app-dos.o $(BUILD)/core.o app.ld
	ld -m elf_i386 --gc-sections -T app.ld $(filter %.o,$^) -o $@
$(BUILD)/KSH.EXE: $(BUILD)/shell.app.elf ../mz/build.py
	python3 ../mz/build.py --k386-app 'KDESK/386 shell' $< $@
$(BUILD)/hello.o: hello.c sdk.h ../filer/filer.h | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -DDOS -c $< -o $@
$(BUILD)/hello.app.elf: $(BUILD)/hello.o $(BUILD)/app-c-start.o $(BUILD)/app-dos.o $(BUILD)/core.o app.ld
	ld -m elf_i386 --gc-sections -T app.ld $(filter %.o,$^) -o $@
$(BUILD)/KHELLO.EXE: $(BUILD)/hello.app.elf ../mz/build.py
	python3 ../mz/build.py --k386-app 'Hello KDESK/386' $< $@
$(BUILD)/app-test: app_test.c app.c app.h | $(BUILD)
	$(CC) -O2 -Wall -Wextra -Werror app_test.c app.c -o $@
test: app-test
app-test: $(BUILD)/app-test
	$(BUILD)/app-test
	python3 -m unittest discover -s ../mz -p 'test_*.py'
.PHONY: app-test
$(BUILD)/runtime.o: app.h

$(BUILD)/runtime.o $(BUILD)/xmem-test: profile.h
$(BUILD)/xmem.o: xmem.c xmem.h abi.h | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -c $< -o $@
$(BUILD)/monitor.elf: $(BUILD)/xmem.o
$(BUILD)/runtime.o $(BUILD)/engine.o $(BUILD)/backing.o $(BUILD)/monitor.o: xmem.h

all: $(BUILD)/XMEM.EXE $(BUILD)/XCHILD.EXE
$(BUILD)/xmemcheck.o: xmemcheck.c sdk.h ../filer/filer.h | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -DDOS -c $< -o $@
$(BUILD)/xmemchild.o: xmemchild.c sdk.h ../filer/filer.h | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -DDOS -c $< -o $@
$(BUILD)/xmemcheck.elf: $(BUILD)/xmemcheck.o $(BUILD)/app-c-start.o $(BUILD)/app-dos.o $(BUILD)/core.o app.ld
	ld -m elf_i386 --gc-sections -T app.ld $(filter %.o,$^) -o $@
$(BUILD)/xmemchild.elf: $(BUILD)/xmemchild.o $(BUILD)/app-c-start.o $(BUILD)/app-dos.o $(BUILD)/core.o app.ld
	ld -m elf_i386 --gc-sections -T app.ld $(filter %.o,$^) -o $@
$(BUILD)/XMEM.EXE: $(BUILD)/xmemcheck.elf ../mz/build.py
	python3 ../mz/build.py --k386-app 'XMS data diagnostic' $< $@
$(BUILD)/XCHILD.EXE: $(BUILD)/xmemchild.elf ../mz/build.py
	python3 ../mz/build.py --k386-app 'XMS ownership diagnostic' $< $@
$(BUILD)/xmem-test: xmem_test.c xmem.c xmem.h abi.h | $(BUILD)
	$(CC) -O2 -Wall -Wextra -Werror xmem_test.c xmem.c -o $@

# Paged XMS array library for text applications (LARGE-DATA.md).
$(BUILD)/xarray-test: xarray_test.c xarray.c xarray.h | $(BUILD)
	$(CC) -O2 -Wall -Wextra -Werror xarray_test.c xarray.c -o $@
test: xarray-test
xarray-test: $(BUILD)/xarray-test
	$(BUILD)/xarray-test
.PHONY: xarray-test

all: $(BUILD)/XARRAY.EXE
$(BUILD)/xarray.o: xarray.c xarray.h sdk.h | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -DDOS -DXARRAY_KAPP -c $< -o $@
$(BUILD)/xarraycheck.o: xarraycheck.c xarray.h sdk.h ../filer/filer.h | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -DDOS -DXARRAY_KAPP -c $< -o $@
$(BUILD)/xarraycheck.elf: $(BUILD)/xarraycheck.o $(BUILD)/xarray.o $(BUILD)/app-c-start.o $(BUILD)/app-dos.o $(BUILD)/core.o app.ld
	ld -m elf_i386 --gc-sections -T app.ld $(filter %.o,$^) -o $@
$(BUILD)/XARRAY.EXE: $(BUILD)/xarraycheck.elf ../mz/build.py
	python3 ../mz/build.py --k386-app 'XMS paged array' $< $@

all: ../k38632/build/K32MEM.EXE
all: ../k38632/build/K32RUN.EXE
../k38632/build/K32RUN.EXE: ../k38632/build/K32MEM.EXE $(wildcard ../k38632/*.c ../k38632/*.h ../k38632/*.py ../k38632/*.S ../k38632/*.ld ../k38632/sdk/* ../k38632/apps/*) ../k38632/Makefile
	$(MAKE) -C ../k38632 all
../k38632/build/K32CPU.COM: ../k38632/probe.S ../k38632/probe.ld ../k38632/Makefile
	$(MAKE) -C ../k38632 all
../k38632/build/K32MEM.EXE: ../k38632/build/K32CPU.COM ../k38632/runtime.S ../k38632/memory-app.S ../k38632/runtime.ld ../mz/build.py
	$(MAKE) -C ../k38632 all
test: k38632-test
k38632-test: ../k38632/build/K32RUN.EXE
	$(MAKE) -C ../k38632 test
.PHONY: k38632-test

$(BUILD)/drives-test: drives_test.c drives.c drives.h ../filer/core.c | $(BUILD)
	$(CC) -Wall -Wextra -Werror -fsanitize=address,undefined -ffunction-sections -fdata-sections drives_test.c drives.c ../filer/core.c -Wl,--gc-sections -o $@
$(BUILD)/zero-test: zero_test.c zero.c backing.h | $(BUILD)
	$(CC) -Wall -Wextra -Werror -fsanitize=address,undefined zero_test.c zero.c -o $@

$(BUILD)/hdd-stats.o: hdd-stats.S | $(BUILD)
	as --32 $< -o $@
$(BUILD)/hdd-test.o: private CFLAGS += -fomit-frame-pointer -fno-inline
$(BUILD)/hdd-test.o: hdd-test.c Makefile sdk.h ../filer/filer.h | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -DDOS -c $< -o $@
$(BUILD)/hdd-test.app.elf: $(BUILD)/hdd-test.o $(BUILD)/app-c-start.o $(BUILD)/hdd-stats.o $(BUILD)/app-dos.o $(BUILD)/core.o app.ld
	ld -m elf_i386 --gc-sections -T app.ld $(filter %.o,$^) -o $@
$(BUILD)/VDOS.EXE: $(BUILD)/hdd-test.app.elf ../mz/build.py
	python3 ../mz/build.py --k386-app 'V86 HDD read-only probe' $< $@
all: $(BUILD)/VDOS.EXE
$(BUILD)/monitor.o $(BUILD)/engine.o $(BUILD)/runtime.o: drives.h

$(BUILD)/bank.o: bank.c bank.h | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -DDOS -c $< -o $@
$(BUILD)/extended.o: extended.c extended.h bank.h runtime.h | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -DDOS -c $< -o $@
$(BUILD)/monitor.elf: $(BUILD)/bank.o $(BUILD)/extended.o

all: kxms32-all
kxms32-all:
	$(MAKE) -C ../kxms32 all
test: kxms32-test
kxms32-test:
	$(MAKE) -C ../kxms32 test
.PHONY: kxms32-all kxms32-test

$(BUILD)/video.o: video.c video.h ../kvideo/video.h runtime.h resources.h | $(BUILD)
	$(CC) -m16 -mpreferred-stack-boundary=2 -mincoming-stack-boundary=2 $(CFLAGS) -DDOS -c $< -o $@

all: kvideo-all
kvideo-all:
	$(MAKE) -C ../kvideo all
test: kvideo-test
kvideo-test:
	$(MAKE) -C ../kvideo test
.PHONY: kvideo-all kvideo-test

$(BUILD)/monitor.o $(BUILD)/runtime.o $(BUILD)/engine.o: video.h ../kvideo/video.h text.h backing.h
