# Fresh CI checkout. All prerequisites own separate build directories.
DOSBOX ?= /usr/bin/dosbox
WORK := .work/pc98-dos4
JWASM := .work/pc98-tools/JWasm/GccUnixR/jwasm

# Python launches independent make processes without jobserver descriptors.
unexport MAKEFLAGS
.PHONY: media core hdd apps
media: core hdd apps
	python3 ports/pc98/dos4.py --work $(WORK) --dosbox $(DOSBOX) --jwasm $(JWASM)

core:
	python3 tools/dos4/build.py prepare --work $(WORK)
	python3 tools/dos4/build.py build --work $(WORK) --dosbox $(DOSBOX) --core dynamic

hdd:
	python3 ports/pc98/toolchain.py --jwasm-only
	python3 ports/pc98/hdd/oem.py --dosbox $(DOSBOX) --jwasm $(JWASM)
	$(MAKE) -C ports/pc98/hdd all test

# Build while NMAKE is running. dos4.py rechecks freshness before packaging.
apps:
	$(MAKE) -C tools/filer all
	$(MAKE) -C tools/editor all
	$(MAKE) -C tools/control all
	$(MAKE) -C tools/window all
