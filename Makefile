# v32cc: an alternate C compiler for the Vircon32 console
#
#   make              build bin/v32cc and the ISO C library (bin/lib/libc.v32a, libc-std.v32a; and for v32nix,
#                     whose console is the kernel's: libc-v32nix.v32a, libc-v32nix-std.v32a -- curses on a tty, no v32term)
#   make compiler     build only bin/v32cc (no C library)
#   make libc         build only the C library archives (builds the compiler first)
#   make debug        build the compiler with -g and no optimization
#   make driver       also build bin/v32cc-driver, the all-in-one's command line running the stages as processes
#   make stagetest    check that the stages and the driver give the all-in-one's objects, assembly and diagnostics
#   make hintstest    check the optimizer hints (-O1 / --emit-hints; docs/HINTS.md)
#   make test         run the self-checking programs (tests/run.py) and the link diagnostics
#   make install      install into ~/bin (a launcher link; the support files go to ~/.local/lib/v32cc)
#   make sysinstall   install system-wide: the compiler in /usr/local/bin, headers and library under
#                     /usr/local/Vircon32/v32tools/{include,library}/v32cc (may need sudo)
#   make uninstall / make sysuninstall   remove what the matching install put there
#   make archive      zip the sources (without build products) to ../v32cc-project.zip
#   make stages       also build bin/v32cpp, bin/v32cc1 and bin/v32ld: the three stages of the compiler as separate
#                     programs (docs/STAGES.md); `make` alone builds only the all-in-one v32cc
#   make clean        remove build/ and bin/ and editor leftovers
#
# Layout:  src/ compiler sources   libc/ the ISO C library (C, built by v32cc itself)
#          inc/ headers (stock Vircon32, freestanding, inc/hosted for --hosted)
#          tests/ regression tests   tools/ vrun and helper scripts   docs/ design notes
#          build/ objects and dependency files (made on demand)   bin/ the finished compiler
#
# The compiler finds its headers and C library relative to its own location
# (<dir>/inc or <dir>/../inc; <dir>/lib or <dir>/../lib), so the layout is:
#
#       in the tree             installed (under $(LIBDIR)/v32cc)
#       bin/v32cc               bin/v32cc
#       bin/lib/libc*.v32a      bin/lib/libc*.v32a
#       inc/                    inc/
#
# bin/lib sits next to the binary, so the in-tree compiler needs no installation to
# find the library. The install targets keep that tree intact and put a symlink to the
# binary into a bin directory (the compiler resolves it through /proc/self/exe on
# Linux). The headers are NOT copied into /usr/local/include, where names such as
# stdint.h and string.h would shadow the host's.
#
# Requires: a C99 compiler and make. Python 3 for the tests, plus the stock
# `assemble` and the `vrun` tool (make vrun; see tools/build-vrun.sh).

PROJ     = v32cc
ARCH    := $(shell uname -m)

CC      ?= gcc
CFLAGS  ?= -O2
override CFLAGS += -ffunction-sections -fdata-sections -std=c99 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers
LIBS     = -lm $(GCFLAG)
comma    = ,
GCFLAG  := $(if $(filter Darwin,$(shell uname -s)),-Wl$(comma)-dead_strip,-Wl$(comma)--gc-sections)

SRC      = src
INC      = inc
BUILD    = build
BIN      = bin
LIBOUT   = $(BIN)/lib

# Install locations (override on the command line, e.g. `make sysinstall PREFIX=/opt`).
# DESTDIR is honoured for packaging.
#   $(SYSBIN)/v32cc                the compiler
#   $(SYSINC)/                     its headers (stock Vircon32, freestanding, hosted/)
#   $(SYSLIBD)/                    the ISO C library archives
# They live under the Vircon32 tools tree, apart from the host's own headers and
# libraries. The path is compiled into the binary as a fallback after the
# locations next to the binary, so changing VROOT needs a rebuild (done
# automatically: the paths are tracked in build/paths.stamp).
PREFIX  ?= /usr/local
VROOT   ?= $(PREFIX)/Vircon32/v32tools
SYSBIN   = $(PREFIX)/bin
SYSINC   = $(VROOT)/include/$(PROJ)
SYSLIBD  = $(VROOT)/library/$(PROJ)
USRLIB  ?= $(HOME)/.local/lib/$(PROJ)

# Python for the tests
PYTHON  ?= python3

# Tools the tests drive. Set these on the command line or in the environment:
#   ASSEMBLE  the stock Vircon32 assembler (`assemble`)
#   VRUN      tools/vrun, built by `make vrun CS=/path/to/ComputerSoftware`
#   V32AS     a v32as binary: with it the tests also build in the enhanced syntax
#   WORK      scratch directory for test output
ASSEMBLE ?= assemble
VRUN     ?= $(BUILD)/vrun
V32AS    ?= $(firstword $(wildcard ../v32as/bin/v32as))
WORK     ?= $(BUILD)/work
CS       ?=

# ---- sources -------------------------------------------------------------------------

SRCS     = util stages tokenize preprocess type parse_expr parse_grammar parse_decl parse_init \
           parse_stmt parse_atomic lint buildscript link gen objfile main
OBJS     = $(addprefix $(BUILD)/obj/,$(addsuffix .o,$(SRCS)))
HDRS     = $(INC)/v32cc.h $(SRC)/parse.h
DEPS     = $(OBJS:.o=.d)

# the ISO C library for --hosted: libc/*.c compiled by v32cc itself, once per assembly syntax
LIBC_SRCS    = $(sort $(wildcard libc/*.c))
LIBC_ALL     = $(basename $(notdir $(LIBC_SRCS)))
# a bare cartridge draws curses and the terminal itself (curses_term.c, term.c); under v32nix the kernel owns the console and
# curses writes to the tty (curses_tty.c): the two libraries differ in those three files, no runtime switch
LIBC_NAMES   = $(filter-out curses_tty,$(LIBC_ALL))
LIBC_NIX_NAMES = $(filter-out term curses_term,$(LIBC_ALL))
LIBC_OBJS    = $(addprefix $(BUILD)/libc/enhanced/,$(addsuffix .v32o,$(LIBC_NAMES)))
LIBC_STD_OBJS= $(addprefix $(BUILD)/libc/standard/,$(addsuffix .v32o,$(LIBC_NAMES)))
LIBC_NIX_OBJS     = $(addprefix $(BUILD)/libc/enhanced/,$(addsuffix .v32o,$(LIBC_NIX_NAMES)))
LIBC_NIX_STD_OBJS = $(addprefix $(BUILD)/libc/standard/,$(addsuffix .v32o,$(LIBC_NIX_NAMES)))
LIBC_HDRS    = $(filter-out $(INC)/v32cc.h,$(wildcard inc/*.h)) $(wildcard inc/hosted/*.h) \
               $(wildcard inc/hosted/*/*.h) $(wildcard inc/vircon32/*.h)
LIBC_A       = $(LIBOUT)/libc.v32a $(LIBOUT)/libc-std.v32a $(LIBOUT)/libc-v32nix.v32a $(LIBOUT)/libc-v32nix-std.v32a

V32CC        = $(BIN)/$(PROJ)

# ---- build ---------------------------------------------------------------------------

all: compiler libc

compiler: $(V32CC)

libc: $(LIBC_A)

debug: override CFLAGS += -g -O0 -DDEBUG
debug: all

$(V32CC): $(OBJS)
	@mkdir -p $(BIN)
	$(CC) $(CFLAGS) -o $@ $(OBJS) $(LIBS)

# -MMD -MP: header dependencies are tracked per object, so the hand-kept header list
# in the old src/Makefile is not needed
$(BUILD)/obj/%.o: $(SRC)/%.c $(HDRS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -iquote $(INC) -MMD -MP -c -o $@ $<

-include $(DEPS)

# ---- the stages as separate programs (docs/STAGES.md) ------------------------------------
# Every stage is the whole object set with a main.o built for it; the linker drops what its main() cannot reach.
STAGE_BINS   = $(BIN)/v32cpp $(BIN)/v32cc1 $(BIN)/v32ld
STAGE_OBJS   = $(filter-out $(BUILD)/obj/main.o,$(OBJS))

stages: $(V32CC) $(STAGE_BINS)

# the driver build: v32cc that runs the three stages as processes (for an OS on the console it is compiled by v32cc --hosted)
driver: $(BIN)/v32cc-driver
$(BIN)/v32cc-driver: $(BUILD)/stage/main_drv.o $(STAGE_OBJS)
	@mkdir -p $(BIN)
	$(CC) $(CFLAGS) -o $@ $^ $(LIBS)
STAGE_drv = 4

$(BUILD)/stage/main_%.o: $(SRC)/main.c $(HDRS) $(BUILD)/paths.stamp
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -iquote $(INC) -DV32CC_INCDIR='"$(SYSINC)"' -DV32CC_LIBDIR='"$(SYSLIBD)"' \
	      -DV32CC_STAGE=$(STAGE_$*) -MMD -MP -c -o $@ $<

STAGE_cpp = 1
STAGE_cc1 = 2
STAGE_ld  = 3

$(BIN)/v32cpp: $(BUILD)/stage/main_cpp.o $(STAGE_OBJS)
$(BIN)/v32cc1: $(BUILD)/stage/main_cc1.o $(STAGE_OBJS)
$(BIN)/v32ld:  $(BUILD)/stage/main_ld.o  $(STAGE_OBJS)
$(STAGE_BINS):
	@mkdir -p $(BIN)
	$(CC) $(CFLAGS) -o $@ $^ $(LIBS)

STAGE_DEPS = $(addprefix $(BUILD)/stage/main_,cpp.d cc1.d ld.d drv.d)
$(STAGE_DEPS): ;
-include $(STAGE_DEPS)

# main.o carries the installed header and library locations
$(BUILD)/obj/main.o: override CFLAGS += -DV32CC_INCDIR='"$(SYSINC)"' -DV32CC_LIBDIR='"$(SYSLIBD)"'
$(BUILD)/obj/main.o: $(BUILD)/paths.stamp

$(BUILD)/paths.stamp: FORCE
	@mkdir -p $(BUILD)
	@echo '$(SYSINC) $(SYSLIBD)' | cmp -s - $@ || echo '$(SYSINC) $(SYSLIBD)' > $@
FORCE:

$(LIBOUT)/libc.v32a: $(LIBC_OBJS) | $(V32CC)
	@mkdir -p $(LIBOUT)
	$(V32CC) --archive -o $@ $(LIBC_OBJS)

$(LIBOUT)/libc-std.v32a: $(LIBC_STD_OBJS) | $(V32CC)
	@mkdir -p $(LIBOUT)
	$(V32CC) --archive -o $@ $(LIBC_STD_OBJS)

$(LIBOUT)/libc-v32nix.v32a: $(LIBC_NIX_OBJS) | $(V32CC)
	@mkdir -p $(LIBOUT)
	$(V32CC) --archive -o $@ $(LIBC_NIX_OBJS)

$(LIBOUT)/libc-v32nix-std.v32a: $(LIBC_NIX_STD_OBJS) | $(V32CC)
	@mkdir -p $(LIBOUT)
	$(V32CC) --archive -o $@ $(LIBC_NIX_STD_OBJS)

$(BUILD)/libc/enhanced/%.v32o: libc/%.c $(V32CC) $(LIBC_HDRS) $(wildcard libc/*.h)
	@mkdir -p $(dir $@)
	$(V32CC) -c --hosted --null 0 -w $< -o $@

$(BUILD)/libc/standard/%.v32o: libc/%.c $(V32CC) $(LIBC_HDRS) $(wildcard libc/*.h)
	@mkdir -p $(dir $@)
	$(V32CC) -c --hosted --null 0 --standard -w $< -o $@

# ---- tests ---------------------------------------------------------------------------
#
# `make test` needs the stock assembler and vrun:
#     make test ASSEMBLE=/path/to/assemble VRUN=/path/to/vrun [V32AS=bin/v32as]
# (`make vrun CS=/path/to/ComputerSoftware` builds vrun into build/vrun.)
# The remaining targets name the scripts they run; see README.md and tests/*.py.

# the vrun console runner (tools/vrun.cpp against the ComputerSoftware sources)
vrun: $(BUILD)/vrun

$(BUILD)/vrun: tools/vrun.cpp tools/build-vrun.sh
	@test -n "$(CS)" || { echo "make vrun: set CS=/path/to/ComputerSoftware"; exit 2; }
	@mkdir -p $(BUILD)
	sh tools/build-vrun.sh "$(CS)" $@

# the cheap check: the compiler builds, links diagnostics come out right, the stages give the all-in-one's results
check: all stagetest hintstest debugtest
	@mkdir -p $(WORK)/linkerr
	$(PYTHON) tests/linkerr.py $(V32CC) $(WORK)/linkerr
	$(PYTHON) tests/symlinks.py $(V32CC) $(WORK)/symlinks

# the stages as a pipeline: byte-identical objects and assembly, same diagnostics (needs no assembler or console)
stagetest: stages driver
	@mkdir -p $(WORK)/stages
	$(PYTHON) tests/stages.py $(BIN) $(WORK)/stages

# the ;@ hints for v32opt (docs/HINTS.md); V32OPT=/path/to/v32opt also runs the optimizer over the result
V32OPT ?=
hintstest: stages driver
	@mkdir -p $(WORK)/hints
	$(PYTHON) tests/hints.py $(BIN) $(WORK)/hints $(V32OPT)

# the ;@src / ;@var / ;@scope markers of -g (docs/DEBUG.md); V32AS=/path/to/v32as and V32OPT=/path/to/v32opt also run those tools over them
debugtest: stages driver
	@mkdir -p $(WORK)/debuginfo
	$(PYTHON) tests/debuginfo.py $(BIN) $(WORK)/debuginfo "$(V32AS)" "$(V32OPT)"

# the self-checking programs again, each run unoptimized and through v32opt at several levels (compiled with hints, as
# `-O1` does): the optimizer must not change what they compute, whatever the hints ask of it (docs/HINTS.md).
# Needs v32opt as well as the tools `make test` needs:  make optexec V32OPT=/path/to/v32opt
OPTLEVELS ?= -O1,-O2,-O3,-Os,-O3 -floop-unroll-partial
optexec: all
	@test -x "$(V32OPT)" || { echo "make optexec: set V32OPT=/path/to/v32opt"; exit 2; }
	@command -v $(ASSEMBLE) >/dev/null 2>&1 || test -x "$(ASSEMBLE)" || \
	    { echo "make optexec: stock 'assemble' not found; set ASSEMBLE=/path/to/assemble"; exit 2; }
	@test -x "$(VRUN)" || { echo "make optexec: vrun not found at '$(VRUN)'; set VRUN= or run 'make vrun CS=...'"; exit 2; }
	@mkdir -p $(WORK)/optexec
	$(PYTHON) tests/optexec.py $(V32CC) $(V32OPT) $(ASSEMBLE) $(VRUN) $(WORK)/optexec "$(OPTLEVELS)" tests/c/t_*.c

# self-checking programs: whole-program and separate builds (and enhanced syntax with V32AS)
test: all
	@command -v $(ASSEMBLE) >/dev/null 2>&1 || test -x "$(ASSEMBLE)" || \
	    { echo "make test: stock 'assemble' not found; set ASSEMBLE=/path/to/assemble"; exit 2; }
	@test -x "$(VRUN)" || { echo "make test: vrun not found at '$(VRUN)'; set VRUN= or run 'make vrun CS=...'"; exit 2; }
	@mkdir -p $(WORK)/run $(WORK)/linkerr
	V32_AS="$(V32AS)" $(PYTHON) tests/run.py $(ASSEMBLE) $(VRUN) $(V32CC) $(WORK)/run
	$(PYTHON) tests/linkerr.py $(V32CC) $(WORK)/linkerr

# the compiler, built by itself, compiles its own sources on the console (needs v32as, vrun)
# the stages inside the memory of a v32nix process slot (docs/MEMORY.md): v32cpp and v32cc1 run on the console with the
# heap cut to a budget.  NIX=/path/to/v32nix adds the cases that need its sources (sh.c, the kernel's fs.c).
NIX ?= -
memtest: stages
	@test -n "$(V32AS)" || { echo "make memtest: set V32AS=/path/to/v32as"; exit 2; }
	@test -x "$(VRUN)" || { echo "make memtest: vrun not found at '$(VRUN)'; set VRUN= or run 'make vrun CS=...'"; exit 2; }
	@mkdir -p $(WORK)/memtest
	$(PYTHON) tools/stagemeasure/memtest.py . $(NIX) $(V32AS) $(VRUN) $(WORK)/memtest

selfhost: all
	@test -n "$(V32AS)" || { echo "make selfhost: set V32AS=/path/to/v32as"; exit 2; }
	@mkdir -p $(WORK)/selfhost
	$(PYTHON) tests/selfhost.py $(V32CC) $(V32AS) $(VRUN) $(WORK)/selfhost

# Molay's POSIX example programs (examples/molay) build with the POSIX layer
molay: all
	@test -n "$(V32AS)" || { echo "make molay: set V32AS=/path/to/v32as"; exit 2; }
	@mkdir -p $(WORK)/molay
	$(PYTHON) tests/molay.py $(V32CC) $(V32AS) $(WORK)/molay

# memory-card file tests (needs V32_PACKROM and V32_BIOS in the environment)
card: all
	@mkdir -p $(WORK)/card
	$(PYTHON) tests/card.py $(V32CC) $(V32AS) $(VRUN) $(WORK)/card

# differential tests against the stock compiler: make difftest STOCKBIN=/dir/with/compile
difftest: all
	@test -n "$(STOCKBIN)" || { echo "make difftest: set STOCKBIN= to the stock tools' directory"; exit 2; }
	@mkdir -p $(WORK)/difftest
	$(PYTHON) tests/difftest.py $(STOCKBIN) $(VRUN) $(V32CC) $(WORK)/difftest tests/stock/*.c

# smoke test: compile and run nothing, just prove the compiler and library work end to end
smoke: all
	@mkdir -p $(WORK)/smoke
	@printf '#include <stdio.h>\nint main(void) { printf("hello\\n"); return 0; }\n' > $(WORK)/smoke/hello.c
	$(V32CC) --hosted $(WORK)/smoke/hello.c -o $(WORK)/smoke/hello.asm
	$(V32CC) --hosted --standard $(WORK)/smoke/hello.c -o $(WORK)/smoke/hello-std.asm
	@echo "smoke: ok ($(WORK)/smoke/hello.asm, hello-std.asm)"

# ---- install -------------------------------------------------------------------------

# `make install`: the tree (bin/, bin/lib, inc/) goes to $(USRLIB), a link to the
# binary into ~/bin (or ~/bin/bin.<arch> when that directory exists, as for v32opt)
install: all
	@install -d $(USRLIB)/bin $(USRLIB)/bin/lib $(USRLIB)/inc
	install -m 755 $(V32CC) $(USRLIB)/bin/$(PROJ)
	install -m 644 $(LIBC_A) $(USRLIB)/bin/lib/
	cp -R inc/. $(USRLIB)/inc/
	rm -f $(USRLIB)/inc/v32cc.h
	@if [ -d $(HOME)/bin/bin.$(ARCH) ]; then d=$(HOME)/bin/bin.$(ARCH); \
	 else d=$(HOME)/bin; mkdir -p $$d; fi; \
	 ln -sf $(USRLIB)/bin/$(PROJ) $$d/$(PROJ); \
	 echo "Installed $(PROJ): $(USRLIB), linked from $$d/$(PROJ)"

uninstall:
	rm -f $(HOME)/bin/bin.$(ARCH)/$(PROJ) $(HOME)/bin/$(PROJ)
	rm -rf $(USRLIB)

# `make sysinstall`: the compiler to $(SYSBIN), headers to $(SYSINC), library archives to
# $(SYSLIBD), documentation to $(PREFIX)/share/doc/v32cc. May need sudo.
sysinstall: all
	install -d $(DESTDIR)$(SYSBIN) $(DESTDIR)$(SYSINC) $(DESTDIR)$(SYSLIBD) \
	           $(DESTDIR)$(PREFIX)/share/doc/$(PROJ)
	install -m 755 $(V32CC) $(DESTDIR)$(SYSBIN)/$(PROJ)
	cp -R inc/. $(DESTDIR)$(SYSINC)/
	rm -f $(DESTDIR)$(SYSINC)/v32cc.h
	install -m 644 $(LIBC_A) $(DESTDIR)$(SYSLIBD)/
	install -m 644 README.md LICENSE docs/*.md $(DESTDIR)$(PREFIX)/share/doc/$(PROJ)/
	@echo "Installed $(PROJ) to $(SYSBIN); headers in $(SYSINC), libraries in $(SYSLIBD)"

sysuninstall:
	rm -f $(DESTDIR)$(SYSBIN)/$(PROJ)
	rm -rf $(DESTDIR)$(SYSINC) $(DESTDIR)$(SYSLIBD) $(DESTDIR)$(PREFIX)/share/doc/$(PROJ)

# ---- housekeeping --------------------------------------------------------------------

clean:
	@rm -rvf $(BUILD) $(BIN) .*.sw[op] *~ core *.patch ../$(PROJ)-project.zip *.zip
	@rm -rf src/*.o src/$(PROJ) lib

archive: clean
	@zip -r ../$(PROJ)-project.zip . -x '.git/*' 'build/*' 'bin/*'

.PHONY: FORCE all compiler stages driver stagetest hintstest optexec libc debug vrun check test selfhost memtest molay card difftest smoke \
        install uninstall sysinstall sysuninstall clean archive
