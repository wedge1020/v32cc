# v32cc: an alternate C compiler for the Vircon32 console
#
# Building
#   make              build bin/v32cc and the C library (bin/lib/libc.v32a, libc-std.v32a; and for v32nix,
#                     whose console is the kernel's: libc-v32nix.v32a, libc-v32nix-std.v32a -- curses on a tty, no v32term)
#   make compiler     build only bin/v32cc (no C library)
#   make libc         build only the C library archives (builds the compiler first)
#   make debug        build the compiler with -g and no optimization
#   make stages       also build bin/v32cpp, bin/v32cc1 and bin/v32ld: the three stages of the compiler as separate
#                     programs (docs/STAGES.md); `make` alone builds only the all-in-one v32cc
#   make driver       also build bin/v32cc-driver, the all-in-one's command line running the stages as processes
#   make version      reads the version from inc/v32cc.h and stamps it everywhere it is written; VERSION=X writes X into the header first
#                     (V32CC_VERSION in inc/v32cc.h, the .TH line of every man page, English, Spanish and French, with the
#                     date in each language, the lines of the READMEs, NOTES.md and CHANGES.md that name it) and prints it:
#                         make version VERSION=20261126-dev [VDATE=2026-11-26]     (V= is the old spelling; VDATE defaults to today)
#   make showversion  only print the version string (what `v32cc --version` prints)
#   make clean        remove build/ and bin/, __pycache__ directories, editor leftovers, *.zip and *.patch
#
# Checking (the tests need python3; the ones marked * also need the stock `assemble` and the `vrun` tool, see below)
#   make check        the cheap self-test, no console needed: stagetest hintstest debugtest, the link diagnostics
#                     (tests/linkerr.py), tests/symlinks.py, tests/outdirs.py, tests/asmlabels.py, tests/constinit.py, tests/tagtype.py, tests/tilemap.py and mancheck
#   make stagetest    check that the stages and the driver give the all-in-one's objects, assembly and diagnostics
#   make hintstest    check the optimizer hints (-O1 / --emit-hints; docs/HINTS.md)
#   make debugtest    check the -g markers (docs/DEBUG.md)
#   make mancheck     lint the man pages in man/man1 and man/man3 (needs only sh and awk; also runs mandoc -Tlint and
#                     man -l when they are installed)
#   make test *       run the self-checking programs (tests/run.py) and the link diagnostics
#   make smoke        compile a hello world with --hosted (output only, nothing is run)
#   make vrun         build v32sim's oracle tools (vrun = v32orun --compat=vrun):  make vrun CS=/path/to/ComputerSoftware
#   make optexec *    run tests/c through v32opt at several levels (V32OPT=/path/to/v32opt)
#   make selfhost *   v32cc built by v32cc compiles its own sources on the console (V32AS=...)
#   make memtest *    the stages inside the heap of a v32nix process slot (docs/MEMORY.md; V32AS=...)
#   make molay        build Molay's example programs (examples/molay; V32AS=...)
#   make card         memory-card file tests (V32AS=..., V32_PACKROM and V32_BIOS in the environment)
#   make difftest *   compare with the stock compiler: make difftest STOCKBIN=/dir/with/compile
#   make realcheck    v32cc (as the drop-in `compile`) against the stock compiler on the stock compiler's own
#                     tests (tests/realcheck.py): finds ComputerSoftware (CS=, ../ComputerSoftware[.git]) or clones
#                     it, builds the stock compile and assemble (g++, no SDL), compares acceptance and, when
#                     v32sim's vrun is found, the programs' RAM, against tests/realcheck_expect.txt
#
# Installing
#   make install      install into ~/bin (a launcher link; the support files go to ~/.local/lib/v32cc, the man pages to
#                     ~/.local/share/man)
#   DEST_LANG=en|es|fr   (install and sysinstall; default en) the language of the installed man pages (section 1: v32cc, v32cc1,
#                     v32cpp, v32ld; the library pages in section 3 are English only) and documents (README.md, USAGE.md),
#                     installed under their usual names; a page or document with no translation is installed in English
#   make sysinstall   install system-wide: the compiler in /usr/local/bin, headers and library under
#                     /usr/local/Vircon32/v32tools/{include,library}/v32cc, the documentation in /usr/local/share/doc/v32cc
#                     and the man pages in /usr/local/share/man (may need sudo; PREFIX, VROOT, MANDIR and DESTDIR can be set)
#   make man-install / man-uninstall   only the man pages (into $(MANDIR), default $(PREFIX)/share/man)
#   make uninstall / make sysuninstall   remove what the matching install put there
#   make release-build   this system's release zip, in build/dist; make release-upload puts it into the release
#   make archive      clean, then zip the sources (without build products) to ../v32cc-project-YYYYMMDD.zip, YYYYMMDD being
#                     the date part of the version (V32CC_VERSION), not today's date
#
# Layout:  src/ compiler sources   libc/ the C library (C, built by v32cc itself)
#          inc/ headers (stock Vircon32, freestanding, inc/hosted for --hosted)
#          tests/ regression tests   tools/ helper scripts   docs/ design notes
#          build/ objects and dependency files (made on demand)   bin/ the finished compiler
#
# The  compiler finds  its  headers and  C library  relative  to its  own
# location (<dir>/inc or <dir>/../inc; <dir>/lib or <dir>/../lib), so the
# layout is:
#
#       in the tree             installed (make install: under $(USRLIB))
#       bin/v32cc               bin/v32cc
#       bin/lib/libc*.v32a      bin/lib/libc*.v32a
#       inc/                    inc/
#
# bin/lib  sits next  to the  binary, so  the in-tree  compiler needs  no
# installation to  find the library.  The install targets keep  that tree
# intact  and put  a symlink  to  the binary  into a  bin directory  (the
# compiler resolves it through /proc/self/exe  on Linux). The headers are
# NOT copied  into /usr/local/include, where  names such as  stdint.h and
# string.h would shadow the host's.
#
# Requires: a  C99 compiler and  make. Python 3  for the tests,  plus the
# stock  `assemble`  and the  `vrun`  tool  (make vrun:  v32sim's  oracle
# tools).
#
PROJ     = v32cc
ARCH    := $(shell uname -m)

# The one  place the  version is  written is  inc/v32cc.h (V32CC_VERSION,
# printed by `--version`);  the man pages carry it in  their .TH line and
# `make mancheck`  reports a page  that disagrees. This is  a development
# string, not a release number.
#
VERSION := $(shell sed -n 's/^\#define V32CC_VERSION "\(.*\)".*/\1/p' inc/v32cc.h)
# The date part (YYYYMMDD) of VERSION names the project archive: `make archive` writes
# ../v32cc-project-YYYYMMDD.zip ("20261126-dev" -> ../v32cc-project-20261126.zip)
ARCHDATE := $(shell echo '$(VERSION)' | sed 's/^\([0-9]\{8\}\).*/\1/')

# running the  tests must not  leave __pycache__ directories in  the tree
# (the tests do not need them)
#
export PYTHONDONTWRITEBYTECODE = 1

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

# Install locations (override on the  command line, e.g. `make sysinstall
# PREFIX=/opt`) DESTDIR is honoured for packaging
#
#   $(SYSBIN)/v32cc  the compiler
#   $(SYSINC)/       its headers (stock Vircon32, freestanding, hosted/)
#   $(SYSLIBD)/      the C library archives
#
# They live  under the  Vircon32 tools  tree, apart  from the  host's own
# headers  and  libraries.  The  path  is compiled  into  the  binary  as
# a  fallback  after  the  locations  next to  the  binary,  so  changing
# VROOT needs  a rebuild  (done automatically: the  paths are  tracked in
# build/paths.stamp).
#
PREFIX  ?= /usr/local
VROOT   ?= $(PREFIX)/Vircon32/v32tools
SYSBIN   = $(PREFIX)/bin
SYSINC   = $(VROOT)/include/$(PROJ)
SYSLIBD  = $(VROOT)/library/$(PROJ)
USRLIB  ?= $(HOME)/.local/lib/$(PROJ)

# Man  pages: man/man1/*.1  and  man/man3/*.3. `make  install` puts  them
# under USRMAN, `make sysinstall` under MANDIR.
#
MANDIR  ?= $(PREFIX)/share/man
USRMAN  ?= $(HOME)/.local/share/man
MAN1     = $(sort $(wildcard man/man1/*.1))
MAN3     = $(sort $(wildcard man/man3/*.3))
MANPAGES = $(MAN1) $(MAN3)
# The translations of the section 1 pages (man/es/man1, man/fr/man1); the library pages stay English only.
ES_MAN1  = $(sort $(wildcard man/es/man1/*.1))
FR_MAN1  = $(sort $(wildcard man/fr/man1/*.1))

# DEST_LANG (en, es or fr) chooses the language of the documentation `install` and `sysinstall` put down: the section 1
# pages man/<lang>/man1/*.1 go into man1 under the usual names, and README.md / USAGE.md are installed from their
# translation; whatever has no translation (yet) is installed in English.
DEST_LANG ?= en
ifeq ($(DEST_LANG),)
DEST_LANG := en
endif
ifeq ($(filter en es fr,$(DEST_LANG)),)
$(error DEST_LANG must be en, es or fr (not '$(DEST_LANG)'))
endif
MAN1_INST = $(foreach f,$(MAN1),$(or $(wildcard man/$(DEST_LANG)/man1/$(notdir $(f))),$(f)))

# Python for the tests
PYTHON  ?= python3

# Tools  the  tests drive.  Set  these  on the  command  line  or in  the
# environment:
#
#   ASSEMBLE  the stock Vircon32 assembler: `assemble` on PATH, else v32sim's oracle copy, else the one `make realcheck`
#             built (build/work/realcheck/stock-bin)
#   VRUN      v32sim's vrun (a thin wrapper over its v32orun): `make vrun` builds v32sim's oracle tools (from CS, found
#             as below); V32SIM_HOME names the v32sim tree (default: ../v32sim, ../v32sim.git, ../v32sim-project,
#             ~/.local/lib/v32sim (its `make install`), ~/share/v32sim); else `vrun` on PATH
#   V32AS     a v32as binary (../v32as, ../v32as.git, ../v32as-project, else on PATH): with it the tests also build in the
#             enhanced syntax
#   CS        a ComputerSoftware checkout (default: ../ComputerSoftware, ../ComputerSoftware.git, else the clone
#             `make realcheck` made)
#   WORK      scratch directory for test output
#
WORK     ?= $(BUILD)/work
which     = $(firstword $(foreach d,$(subst :, ,$(PATH)),$(wildcard $(d)/$(1))))
V32SIM_HOME ?= $(firstword $(wildcard ../v32sim ../v32sim.git ../v32sim-project $(HOME)/.local/lib/v32sim $(HOME)/share/v32sim))
ASSEMBLE ?= $(firstword $(call which,assemble) $(wildcard $(V32SIM_HOME)/tools/oracle/bin/assemble $(WORK)/realcheck/stock-bin/assemble) assemble)
VRUN     ?= $(firstword $(wildcard $(V32SIM_HOME)/tools/oracle/bin/vrun) $(call which,vrun) vrun)
V32AS    ?= $(firstword $(wildcard ../v32as/bin/v32as ../v32as.git/bin/v32as ../v32as-project/bin/v32as) $(call which,v32as))
CS       ?= $(firstword $(wildcard ../ComputerSoftware/DevelopmentTools ../ComputerSoftware.git/DevelopmentTools \
                                   $(WORK)/realcheck/ComputerSoftware/DevelopmentTools))
override CS := $(patsubst %/DevelopmentTools,%,$(CS))

# ---- sources ---------------------------------------------------------------

SRCS     = util stages tokenize preprocess v32synth tmx type parse_expr parse_grammar parse_decl parse_init \
           parse_stmt parse_atomic parse_wide lint buildscript link gen clobbers objfile main
OBJS     = $(addprefix $(BUILD)/obj/,$(addsuffix .o,$(SRCS)))
HDRS     = $(INC)/v32cc.h $(SRC)/parse.h
DEPS     = $(OBJS:.o=.d)

# the C library for --hosted: libc/*.c compiled by v32cc itself, once per
# assembly syntax

LIBC_SRCS    = $(sort $(wildcard libc/*.c))
LIBC_ALL     = $(basename $(notdir $(LIBC_SRCS)))

# a bare cartridge  draws curses and the  terminal itself (curses_term.c,
# term.c); under v32nix the kernel owns  the console and curses writes to
# the tty (curses_tty.c): the two  libraries differ in those three files,
# no runtime switch
#
LIBC_NAMES   = $(filter-out curses_tty,$(LIBC_ALL))
LIBC_NIX_NAMES = $(filter-out term curses_term,$(LIBC_ALL))
LIBC_OBJS    = $(addprefix $(BUILD)/libc/enhanced/,$(addsuffix .v32o,$(LIBC_NAMES)))
LIBC_STD_OBJS= $(addprefix $(BUILD)/libc/standard/,$(addsuffix .v32o,$(LIBC_NAMES)))
LIBC_NIX_OBJS     = $(addprefix $(BUILD)/libc/enhanced/,$(addsuffix .v32o,$(LIBC_NIX_NAMES)))
LIBC_NIX_STD_OBJS = $(addprefix $(BUILD)/libc/standard/,$(addsuffix .v32o,$(LIBC_NIX_NAMES)))
LIBC_HDRS    = $(filter-out $(INC)/v32cc.h,$(wildcard inc/*.h)) $(wildcard inc/hosted/*.h) \
               $(wildcard inc/hosted/*/*.h) $(wildcard inc/vircon32/*.h)
LIBC_A       = $(LIBOUT)/libc.v32a $(LIBOUT)/libc-std.v32a $(LIBOUT)/libc-v32nix.v32a $(LIBOUT)/libc-v32nix-std.v32a

# --long-long=64 (docs/LONGLONG.md): the run-time library of the long long operations, and the C library once more
# compiled with a 64-bit long long (printf's %lld, strtoll, ...)
LIBV32LL_A   = $(LIBOUT)/libv32ll.v32a $(LIBOUT)/libv32ll-std.v32a
# --malloc=tlsf (docs/TLSF.md): bare console, for NULL -1 and NULL 0, and the hosted entry points (core in libc/tlsf.c)
LIBV32TLSF_A = $(LIBOUT)/libv32tlsf.v32a $(LIBOUT)/libv32tlsf-std.v32a $(LIBOUT)/libv32tlsf-null0.v32a \
               $(LIBOUT)/libv32tlsf-null0-std.v32a $(LIBOUT)/libv32tlsf-hosted.v32a $(LIBOUT)/libv32tlsf-hosted-std.v32a
LIBC_LL64_OBJS         = $(addprefix $(BUILD)/libc/ll64/,$(addsuffix .v32o,$(LIBC_NAMES)))
LIBC_LL64_STD_OBJS     = $(addprefix $(BUILD)/libc/ll64-standard/,$(addsuffix .v32o,$(LIBC_NAMES)))
LIBC_NIX_LL64_OBJS     = $(addprefix $(BUILD)/libc/ll64/,$(addsuffix .v32o,$(LIBC_NIX_NAMES)))
LIBC_NIX_LL64_STD_OBJS = $(addprefix $(BUILD)/libc/ll64-standard/,$(addsuffix .v32o,$(LIBC_NIX_NAMES)))
LIBC_LL64_A  = $(LIBOUT)/libc-ll64.v32a $(LIBOUT)/libc-ll64-std.v32a $(LIBOUT)/libc-v32nix-ll64.v32a \
               $(LIBOUT)/libc-v32nix-ll64-std.v32a

V32CC        = $(BIN)/$(PROJ)

# ---- build -----------------------------------------------------------------

all: compiler libc

compiler: $(V32CC)

libc: $(LIBC_A) $(LIBV32LL_A) $(LIBC_LL64_A) $(LIBV32TLSF_A)

debug: override CFLAGS += -g -O0 -DDEBUG
debug: all

$(V32CC): $(OBJS)
	@mkdir -p $(BIN)
	$(CC) $(CFLAGS) -o $@ $(OBJS) $(LIBS)

# -MMD -MP:  header dependencies are tracked  per object (build/obj/*.d),
# so no header list is kept by hand
#
$(BUILD)/obj/%.o: $(SRC)/%.c $(HDRS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -iquote $(INC) -MMD -MP -c -o $@ $<

-include $(DEPS)

# ---- the stages as separate programs (docs/STAGES.md) ----------------------
#
# Every stage  is the whole  object set with a  main.o built for  it; the
# linker drops what its main() cannot reach.
#
STAGE_BINS   = $(BIN)/v32cpp $(BIN)/v32cc1 $(BIN)/v32ld
STAGE_OBJS   = $(filter-out $(BUILD)/obj/main.o,$(OBJS))

stages: $(V32CC) $(STAGE_BINS)

# the driver build: v32cc that runs the three stages as processes (for an
# OS on the console it is compiled by v32cc --hosted)
#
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

$(LIBOUT)/libv32ll.v32a: $(BUILD)/rtlib/enhanced/v32ll.v32o | $(V32CC)
	@mkdir -p $(LIBOUT)
	$(V32CC) --archive -o $@ $<

$(LIBOUT)/libv32ll-std.v32a: $(BUILD)/rtlib/standard/v32ll.v32o | $(V32CC)
	@mkdir -p $(LIBOUT)
	$(V32CC) --archive -o $@ $<

$(LIBOUT)/libv32tlsf.v32a: $(BUILD)/rtlib/tlsf/bare/tlsf_bare.v32o | $(V32CC)
	@mkdir -p $(LIBOUT)
	$(V32CC) --archive -o $@ $<

$(BUILD)/rtlib/tlsf/bare/tlsf_bare.v32o: rtlib/tlsf_bare.c inc/v32tlsf.h libc/v32lock.h $(V32CC)
	@mkdir -p $(dir $@)
	$(V32CC) -c -w $< -o $@

$(LIBOUT)/libv32tlsf-std.v32a: $(BUILD)/rtlib/tlsf/bare-std/tlsf_bare.v32o | $(V32CC)
	@mkdir -p $(LIBOUT)
	$(V32CC) --archive -o $@ $<

$(BUILD)/rtlib/tlsf/bare-std/tlsf_bare.v32o: rtlib/tlsf_bare.c inc/v32tlsf.h libc/v32lock.h $(V32CC)
	@mkdir -p $(dir $@)
	$(V32CC) -c --standard  -w $< -o $@

$(LIBOUT)/libv32tlsf-null0.v32a: $(BUILD)/rtlib/tlsf/null0/tlsf_bare.v32o | $(V32CC)
	@mkdir -p $(LIBOUT)
	$(V32CC) --archive -o $@ $<

$(BUILD)/rtlib/tlsf/null0/tlsf_bare.v32o: rtlib/tlsf_bare.c inc/v32tlsf.h libc/v32lock.h $(V32CC)
	@mkdir -p $(dir $@)
	$(V32CC) -c --null 0  -w $< -o $@

$(LIBOUT)/libv32tlsf-null0-std.v32a: $(BUILD)/rtlib/tlsf/null0-std/tlsf_bare.v32o | $(V32CC)
	@mkdir -p $(LIBOUT)
	$(V32CC) --archive -o $@ $<

$(BUILD)/rtlib/tlsf/null0-std/tlsf_bare.v32o: rtlib/tlsf_bare.c inc/v32tlsf.h libc/v32lock.h $(V32CC)
	@mkdir -p $(dir $@)
	$(V32CC) -c --null 0 --standard  -w $< -o $@

$(LIBOUT)/libv32tlsf-hosted.v32a: $(BUILD)/rtlib/tlsf/hosted/tlsf_hosted.v32o | $(V32CC)
	@mkdir -p $(LIBOUT)
	$(V32CC) --archive -o $@ $<

$(BUILD)/rtlib/tlsf/hosted/tlsf_hosted.v32o: rtlib/tlsf_hosted.c inc/v32tlsf.h libc/v32lock.h $(V32CC)
	@mkdir -p $(dir $@)
	$(V32CC) -c --hosted --null 0  -w $< -o $@

$(LIBOUT)/libv32tlsf-hosted-std.v32a: $(BUILD)/rtlib/tlsf/hosted-std/tlsf_hosted.v32o | $(V32CC)
	@mkdir -p $(LIBOUT)
	$(V32CC) --archive -o $@ $<

$(BUILD)/rtlib/tlsf/hosted-std/tlsf_hosted.v32o: rtlib/tlsf_hosted.c inc/v32tlsf.h libc/v32lock.h $(V32CC)
	@mkdir -p $(dir $@)
	$(V32CC) -c --hosted --null 0 --standard  -w $< -o $@

$(BUILD)/rtlib/enhanced/%.v32o: rtlib/%.c $(V32CC)
	@mkdir -p $(dir $@)
	$(V32CC) -c --long-long=64 -w $< -o $@

$(BUILD)/rtlib/standard/%.v32o: rtlib/%.c $(V32CC)
	@mkdir -p $(dir $@)
	$(V32CC) -c --long-long=64 --standard -w $< -o $@

$(LIBOUT)/libc-ll64.v32a: $(LIBC_LL64_OBJS) | $(V32CC)
	@mkdir -p $(LIBOUT)
	$(V32CC) --archive -o $@ $(LIBC_LL64_OBJS)

$(LIBOUT)/libc-ll64-std.v32a: $(LIBC_LL64_STD_OBJS) | $(V32CC)
	@mkdir -p $(LIBOUT)
	$(V32CC) --archive -o $@ $(LIBC_LL64_STD_OBJS)

$(LIBOUT)/libc-v32nix-ll64.v32a: $(LIBC_NIX_LL64_OBJS) | $(V32CC)
	@mkdir -p $(LIBOUT)
	$(V32CC) --archive -o $@ $(LIBC_NIX_LL64_OBJS)

$(LIBOUT)/libc-v32nix-ll64-std.v32a: $(LIBC_NIX_LL64_STD_OBJS) | $(V32CC)
	@mkdir -p $(LIBOUT)
	$(V32CC) --archive -o $@ $(LIBC_NIX_LL64_STD_OBJS)

$(BUILD)/libc/ll64/%.v32o: libc/%.c $(V32CC) $(LIBC_HDRS) $(wildcard libc/*.h)
	@mkdir -p $(dir $@)
	$(V32CC) -c --hosted --null 0 --long-long=64 -w $< -o $@

$(BUILD)/libc/ll64-standard/%.v32o: libc/%.c $(V32CC) $(LIBC_HDRS) $(wildcard libc/*.h)
	@mkdir -p $(dir $@)
	$(V32CC) -c --hosted --null 0 --long-long=64 --standard -w $< -o $@

$(BUILD)/libc/enhanced/%.v32o: libc/%.c $(V32CC) $(LIBC_HDRS) $(wildcard libc/*.h)
	@mkdir -p $(dir $@)
	$(V32CC) -c --hosted --null 0 -w $< -o $@

$(BUILD)/libc/standard/%.v32o: libc/%.c $(V32CC) $(LIBC_HDRS) $(wildcard libc/*.h)
	@mkdir -p $(dir $@)
	$(V32CC) -c --hosted --null 0 --standard -w $< -o $@

# ---- tests -----------------------------------------------------------------
#
# `make test` needs the stock assembler and vrun:
#     make test ASSEMBLE=/path/to/assemble VRUN=/path/to/vrun [V32AS=bin/v32as]
#
# (`make vrun CS=/path/to/ComputerSoftware` builds v32sim's oracle tools,
# vrun among them.)
#
# The  remaining targets  name the  scripts they  run; see  README.md and
# tests/*.py.
#
# the vrun  console runner:  v32cc has  none of its  own; it  is v32sim's
# v32orun under vrun's command line
#
# An installed v32sim (~/.local/lib/v32sim) has the tools already built and
# no Makefile: then there is nothing to build.
#
vrun:
	@test -d "$(V32SIM_HOME)" || { echo "make vrun: v32sim not found; set V32SIM_HOME=/path/to/v32sim"; exit 2; }
	@if test -f "$(V32SIM_HOME)/Makefile"; then \
	    test -n "$(CS)" || { echo "make vrun: no ComputerSoftware checkout found; set CS=/path/to/ComputerSoftware (or run make realcheck, which clones one)"; exit 2; }; \
	    $(MAKE) -C "$(V32SIM_HOME)" oracle COMPUTERSOFTWARE="$(abspath $(CS))"; \
	else \
	    test -x "$(V32SIM_HOME)/tools/oracle/bin/vrun" || { echo "make vrun: $(V32SIM_HOME) has no Makefile and no tools/oracle/bin/vrun"; exit 2; }; \
	fi
	@echo "vrun: $(V32SIM_HOME)/tools/oracle/bin/vrun"

# the cheap check: the compiler builds, links diagnostics come out right,
# the the stages give the all-in-one's results, man pages are well formed
#
check: all stagetest hintstest debugtest mancheck covtest
	@mkdir -p $(WORK)/linkerr
	$(PYTHON) tests/linkerr.py $(V32CC) $(WORK)/linkerr
	$(PYTHON) tests/symlinks.py $(V32CC) $(WORK)/symlinks
	$(PYTHON) tests/outdirs.py $(V32CC) $(WORK)/outdirs
	$(PYTHON) tests/asmlabels.py $(V32CC) $(WORK)/asmlabels
	$(PYTHON) tests/constinit.py $(V32CC) $(WORK)/constinit
	$(PYTHON) tests/tagtype.py $(V32CC) $(WORK)/tagtype
	$(PYTHON) tests/lintgen.py $(V32CC) $(WORK)/lintgen
	$(PYTHON) tests/limits.py $(V32CC) $(WORK)/limits
	$(PYTHON) tests/synth.py $(V32CC) $(WORK)/synth
	$(PYTHON) tests/tilemap.py $(V32CC) $(WORK)/tilemap

# the stages  as a  pipeline: byte-identical  objects and  assembly, same
# diagnostics (needs no assembler or console)
#
stagetest: stages driver
	@mkdir -p $(WORK)/stages
	$(PYTHON) tests/stages.py $(BIN) $(WORK)/stages

# the ;@  hints for  v32opt (docs/HINTS.md);  V32OPT=/path/to/v32opt also
# runs the optimizer over the result
#
V32OPT ?=
hintstest: stages driver
	@mkdir -p $(WORK)/hints
	$(PYTHON) tests/hints.py $(BIN) $(WORK)/hints $(V32OPT)

# the  ;@src   /  ;@var   /  ;@scope   markers  of   -g  (docs/DEBUG.md);
# V32AS=/path/to/v32as  and V32OPT=/path/to/v32opt  also run  those tools
# over them
#
debugtest: stages driver
	@mkdir -p $(WORK)/debuginfo
	$(PYTHON) tests/debuginfo.py $(BIN) $(WORK)/debuginfo "$(V32AS)" "$(V32OPT)"

# the  self-checking programs  again,  each run  unoptimized and  through
# v32opt  at several  levels (compiled  with hints,  as `-O1`  does): the
# optimizer must not change what they  compute, whatever the hints ask of
# it (docs/HINTS.md).
#
# Needs  v32opt as  well as  the tools  `make test`  needs: make  optexec
# V32OPT=/path/to/v32opt
#
OPTLEVELS ?= -O1,-O2,-O3,-Os,-O3 -floop-unroll-partial
optexec: all
	@test -x "$(V32OPT)" || { echo "make optexec: set V32OPT=/path/to/v32opt"; exit 2; }
	@command -v $(ASSEMBLE) >/dev/null 2>&1 || test -x "$(ASSEMBLE)" || \
	    { echo "make optexec: stock 'assemble' not found; set ASSEMBLE=/path/to/assemble"; exit 2; }
	@test -x "$(VRUN)" || { echo "make optexec: vrun not found at '$(VRUN)'; set VRUN= or run 'make vrun CS=...'"; exit 2; }
	@mkdir -p $(WORK)/optexec
	$(PYTHON) tests/optexec.py $(V32CC) $(V32OPT) $(ASSEMBLE) $(VRUN) $(WORK)/optexec "$(OPTLEVELS)" tests/c/t_*.c

# self-checking programs: whole-program and separate builds (and enhanced
# syntax with V32AS)
#
# The console tests need the stock assembler and v32sim's vrun; without them (a v32tools tree with no ComputerSoftware
# checkout, a fresh clone) `make test` runs what needs neither -- make check and the link diagnostics -- says what
# it skipped and how to get the rest, and succeeds, so a meta build's `make test` is not failed by a missing tool.
# TEST_STRICT=1 makes the missing tools an error instead.
test: all
	@if { command -v $(ASSEMBLE) >/dev/null 2>&1 || test -x "$(ASSEMBLE)"; } && \
	    { test -x "$(VRUN)" || command -v "$(VRUN)" >/dev/null 2>&1; }; then \
	    mkdir -p $(WORK)/run $(WORK)/linkerr && \
	    echo "V32_AS=\"$(V32AS)\" $(PYTHON) tests/run.py $(ASSEMBLE) $(VRUN) $(V32CC) $(WORK)/run" && \
	    V32_AS="$(V32AS)" $(PYTHON) tests/run.py $(ASSEMBLE) $(VRUN) $(V32CC) $(WORK)/run && \
	    $(PYTHON) tests/linkerr.py $(V32CC) $(WORK)/linkerr; \
	else \
	    echo "make test: the console tests need the stock 'assemble' (ASSEMBLE='$(ASSEMBLE)') and v32sim's vrun"; \
	    echo "  (VRUN='$(VRUN)', V32SIM_HOME='$(V32SIM_HOME)'). With a ComputerSoftware checkout: make vrun CS=DIR;"; \
	    echo "  make realcheck builds the stock assembler.  Running make check and the link diagnostics instead."; \
	    if [ -n "$(TEST_STRICT)" ]; then exit 2; fi; \
	    $(MAKE) --no-print-directory check && mkdir -p $(WORK)/linkerr && $(PYTHON) tests/linkerr.py $(V32CC) $(WORK)/linkerr && \
	    echo "make test: SKIPPED the console tests (see above); make check and the link diagnostics passed"; \
	fi

# the stages inside the memory of a v32nix process slot (docs/MEMORY.md):
# v32cpp and  v32cc1 run on  the console with the  heap cut to  a budget.
# NIX=/path/to/v32nix adds  the cases  that need  its sources  (sh.c, the
# kernel's fs.c).
#
NIX ?= -
memtest: stages
	@test -n "$(V32AS)" || { echo "make memtest: set V32AS=/path/to/v32as"; exit 2; }
	@test -x "$(VRUN)" || { echo "make memtest: vrun not found at '$(VRUN)'; set VRUN= or run 'make vrun CS=...'"; exit 2; }
	@mkdir -p $(WORK)/memtest
	$(PYTHON) tools/stagemeasure/memtest.py . $(NIX) $(V32AS) $(VRUN) $(WORK)/memtest

# the compiler, built by itself, compiles  its own sources on the console
# (needs v32as, vrun)
#
selfhost: all
	@test -n "$(V32AS)" || { echo "make selfhost: set V32AS=/path/to/v32as"; exit 2; }
	@mkdir -p $(WORK)/selfhost
	$(PYTHON) tests/selfhost.py $(V32CC) $(V32AS) $(VRUN) $(WORK)/selfhost

# Molay's POSIX  example programs  (examples/molay) build with  the POSIX
# layer
#
molay: all
	@test -n "$(V32AS)" || { echo "make molay: set V32AS=/path/to/v32as"; exit 2; }
	@mkdir -p $(WORK)/molay
	$(PYTHON) tests/molay.py $(V32CC) $(V32AS) $(WORK)/molay

# memory-card  file   tests  (needs  V32_PACKROM  and   V32_BIOS  in  the
# environment)
#
card: all
	@mkdir -p $(WORK)/card
	$(PYTHON) tests/card.py $(V32CC) $(V32AS) $(VRUN) $(WORK)/card

# differential   tests  against   the  stock   compiler:  make   difftest
# STOCKBIN=/dir/with/compile
#
# REALCHECK_FLAGS=--update records the outcomes as the new expectations; --no-clone refuses to clone; CORPUS=1 also
# replays the build scripts of vircon32/ConsoleSoftware and CommunityContent (cloned into build/work/realcheck/corpus)
realcheck: all
	@mkdir -p $(WORK)/realcheck
	$(PYTHON) tests/realcheck.py $(if $(CS),--cs "$(CS)") $(if $(wildcard $(VRUN)),--vrun "$(VRUN)") $(if $(CORPUS),--corpus) $(REALCHECK_FLAGS) $(V32CC) $(WORK)/realcheck

difftest: all
	@test -n "$(STOCKBIN)" || { echo "make difftest: set STOCKBIN= to the stock tools' directory"; exit 2; }
	@mkdir -p $(WORK)/difftest
	$(PYTHON) tests/difftest.py $(STOCKBIN) $(VRUN) $(V32CC) $(WORK)/difftest tests/stock/*.c

# smoke  test: compile  and  run  nothing, just  prove  the compiler  and
# library work end to end
#
smoke: all
	@mkdir -p $(WORK)/smoke
	@printf '#include <stdio.h>\nint main(void) { printf("hello\\n"); return 0; }\n' > $(WORK)/smoke/hello.c
	$(V32CC) --hosted $(WORK)/smoke/hello.c -o $(WORK)/smoke/hello.asm
	$(V32CC) --hosted --standard $(WORK)/smoke/hello.c -o $(WORK)/smoke/hello-std.asm
	@echo "smoke: ok ($(WORK)/smoke/hello.asm, hello-std.asm)"

# ---- man pages -------------------------------------------------------------
#
# man/man1/*.1 and man/man3/*.3  are found by wildcard;  with none there,
# man-install does nothing.
#
man-install:
	@if [ -n "$(strip $(MANPAGES))" ]; then \
	   install -d "$(DESTDIR)$(MANDIR)/man1" "$(DESTDIR)$(MANDIR)/man3"; \
	   for f in $(MAN1_INST); do install -m 644 "$$f" "$(DESTDIR)$(MANDIR)/man1/"; done; \
	   for f in $(MAN3); do install -m 644 "$$f" "$(DESTDIR)$(MANDIR)/man3/"; done; \
	   echo "Installed $(words $(MANPAGES)) man pages ($(DEST_LANG)) in $(DESTDIR)$(MANDIR)"; \
	 fi

man-uninstall:
	@for f in $(MAN1); do rm -f "$(DESTDIR)$(MANDIR)/man1/$$(basename "$$f")"; done
	@for f in $(MAN3); do rm -f "$(DESTDIR)$(MANDIR)/man3/$$(basename "$$f")"; done

# The lint needs  only sh and awk.  Each page must have a  .TH line whose
# section is  the one of its  directory, the sections NAME,  SYNOPSIS and
# DESCRIPTION, balanced  .RS/.RE, .nf/.fi  and .EX/.EE, no  line starting
# with an apostrophe  (roff takes it for a control  line) and nothing but
# ASCII. A  version in  the .TH line  of a v32cc  page that  differs from
# V32CC_VERSION is reported  as a note. mandoc -Tlint and  `man -l` (when
# groff is there to run it) are  run in addition. It fails when there are
# no pages.
#
define MANCHECK_AWK
function bad(msg) { printf "%s:%d: %s\n", FILENAME, FNR, msg; errors++ }
FNR == 1 { sect = FILENAME; sub(/^.*\./, "", sect) }
/[^ -~\t]/ { bad("character outside printable ASCII") }
/^'/ { bad("line starts with an apostrophe") }
/^\.TH[ \t]/ { th++; sec = $$3; gsub(/"/, "", sec); if (sec != sect) bad(".TH section " sec " is not " sect) }
/^\.TH[ \t]/ { if (v != "" && index($$0, v) == 0 && tolower($$2) ~ /^"?v32(cc|cpp|cc1|ld)/) printf "%s:%d: note: .TH does not contain the version %s\n", FILENAME, FNR, v }
/^\.SH[ \t]/ { t = $$0; sub(/^\.SH[ \t]+/, "", t); gsub(/"/, "", t); sub(/[ \t]+$$/, "", t); seen[t] = 1 }
/^\.nf/ { if (nf) bad(".nf inside .nf"); nf = 1 }
/^\.fi/ { if (!nf) bad(".fi without .nf"); nf = 0 }
/^\.EX/ { if (ex) bad(".EX inside .EX"); ex = 1 }
/^\.EE/ { if (!ex) bad(".EE without .EX"); ex = 0 }
/^\.RS/ { rs++ }
/^\.RE/ { if (rs == 0) bad(".RE without .RS"); else rs-- }
END {
  if (th == 0) bad("no .TH line"); else if (th > 1) bad("more than one .TH line")
  if (!("NAME" in seen)) bad("missing .SH NAME")
  if (!("SYNOPSIS" in seen)) bad("missing .SH SYNOPSIS")
  if (!("DESCRIPTION" in seen)) bad("missing .SH DESCRIPTION")
  if (nf) bad(".nf without .fi at the end")
  if (ex) bad(".EX without .EE at the end")
  if (rs) bad(rs " .RS without .RE at the end")
  exit errors > 0
}
endef
export MANCHECK_AWK

# the language-coverage map (docs/CONFORMANCE.md): fails when a construct
# starts or stops compiling, so the document gets updated
#
covtest: compiler
	$(PYTHON) tests/coverage.py $(BIN)/v32cc --check tests/coverage_expect.json | tail -3

mancheck:
	@if [ -z "$(strip $(MANPAGES))" ]; then echo "mancheck: no man pages in man/man1 or man/man3"; exit 1; fi
	@status=0; for f in $(MANPAGES); do \
	   LC_ALL=C awk -v v='$(VERSION)' "$$MANCHECK_AWK" "$$f" || status=1; \
	 done; \
	 if command -v mandoc >/dev/null 2>&1; then mandoc -Tlint -Wwarning $(MANPAGES) || status=1; fi; \
	 if command -v groff >/dev/null 2>&1 || command -v nroff >/dev/null 2>&1; then \
	   if man --version >/dev/null 2>&1; then for f in $(MANPAGES); do man -l "$$f" >/dev/null || status=1; done; fi; \
	 fi; \
	 if [ $$status = 0 ]; then echo "mancheck: $(words $(MANPAGES)) pages ok"; else echo "mancheck: FAILED"; fi; \
	 exit $$status

# ---- install ---------------------------------------------------------------

# `make install`:  the tree  (bin/, bin/lib, inc/)  goes to  $(USRLIB), a
# link to the binary into  ~/bin (or ~/bin/bin.<arch> when that directory
# exists, as for v32opt), the man pages into $(USRMAN)
#
install: all
	@install -d "$(USRLIB)/bin" "$(USRLIB)/bin/lib" "$(USRLIB)/inc"
	install -m 755 $(V32CC) "$(USRLIB)/bin/$(PROJ)"
	install -m 644 $(LIBC_A) $(LIBC_LL64_A) $(LIBV32LL_A) $(LIBV32TLSF_A) "$(USRLIB)/bin/lib/"
	cp -R inc/. "$(USRLIB)/inc/"
	rm -f "$(USRLIB)/inc/v32cc.h"
	@if [ -d "$(HOME)/bin/bin.$(ARCH)" ]; then d="$(HOME)/bin/bin.$(ARCH)"; \
	 else d="$(HOME)/bin"; mkdir -p "$$d"; fi; \
	 ln -sf "$(USRLIB)/bin/$(PROJ)" "$$d/$(PROJ)"; \
	 echo "Installed $(PROJ): $(USRLIB), linked from $$d/$(PROJ)"
	@$(MAKE) --no-print-directory man-install DESTDIR= MANDIR="$(USRMAN)" DEST_LANG="$(DEST_LANG)"

uninstall:
	rm -f "$(HOME)/bin/bin.$(ARCH)/$(PROJ)" "$(HOME)/bin/$(PROJ)"
	rm -rf "$(USRLIB)"
	@$(MAKE) --no-print-directory man-uninstall DESTDIR= MANDIR="$(USRMAN)"

# `make   sysinstall`:   the   compiler    to   $(SYSBIN),   headers   to
# $(SYSINC),   library   archives   to   $(SYSLIBD),   documentation   to
# $(PREFIX)/share/doc/v32cc, man pages to $(MANDIR). May need sudo. DEST_LANG=en|es|fr picks the language of the
# documentation and the section 1 pages (above).
#
sysinstall: all
	install -d "$(DESTDIR)$(SYSBIN)" "$(DESTDIR)$(SYSINC)" "$(DESTDIR)$(SYSLIBD)" \
	           "$(DESTDIR)$(PREFIX)/share/doc/$(PROJ)"
	install -m 755 $(V32CC) "$(DESTDIR)$(SYSBIN)/$(PROJ)"
	cp -R inc/. "$(DESTDIR)$(SYSINC)/"
	rm -f "$(DESTDIR)$(SYSINC)/v32cc.h"
	install -m 644 $(LIBC_A) $(LIBC_LL64_A) $(LIBV32LL_A) $(LIBV32TLSF_A) "$(DESTDIR)$(SYSLIBD)/"
	install -m 644 LICENSE "$(DESTDIR)$(PREFIX)/share/doc/$(PROJ)/"
	sh scripts/install_docs.sh $(DEST_LANG) "$(DESTDIR)$(PREFIX)/share/doc/$(PROJ)"
	@$(MAKE) --no-print-directory man-install
	@echo "Installed $(PROJ) to $(SYSBIN); headers in $(SYSINC), libraries in $(SYSLIBD)"

sysuninstall: man-uninstall
	rm -f "$(DESTDIR)$(SYSBIN)/$(PROJ)"
	rm -rf "$(DESTDIR)$(SYSINC)" "$(DESTDIR)$(SYSLIBD)" "$(DESTDIR)$(PREFIX)/share/doc/$(PROJ)"

# ---- housekeeping ----------------------------------------------------------

# The date stamped into the man pages: today's, or VDATE=YYYY-MM-DD. English pages carry "Month d, yyyy"; the
# translations carry it in their language (month names from a table, so the build does not depend on installed locales).
VDATE   ?= $(shell date +%Y-%m-%d)
MAN_Y   := $(shell echo '$(VDATE)' | cut -d- -f1)
MAN_M   := $(shell echo '$(VDATE)' | cut -d- -f2 | sed 's/^0//')
MAN_D   := $(shell echo '$(VDATE)' | cut -d- -f3 | sed 's/^0//')
MANDATE    := $(word $(MAN_M),January February March April May June July August September October November December) $(MAN_D), $(MAN_Y)
MANDATE_ES := $(MAN_D) de $(word $(MAN_M),enero febrero marzo abril mayo junio julio agosto septiembre octubre noviembre diciembre) de $(MAN_Y)
MANDATE_FR := $(if $(filter 1,$(MAN_D)),1er,$(MAN_D)) $(word $(MAN_M),janvier février mars avril mai juin juillet août septembre octobre novembre décembre) $(MAN_Y)

# `make version` reads the version from inc/v32cc.h, the single source, and stamps it into every other place that
# names it. `make version VERSION=20261126-dev` (V=... is the old spelling) first writes the new one into inc/v32cc.h; then the same: the .TH line of each
# man page (English, man/es and man/fr, with the date in the page's language), the sentences of README.md,
# README.es.md, README.fr.md, NOTES.md and CHANGES.md that name it. Rebuild afterwards so the binary picks it up.
# (VERSION is also the Makefile's own variable, read from the header above; on the command line it overrides that.)
ifeq ($(origin VERSION),command line)
NEWVER := $(VERSION)
else ifeq ($(origin V),command line)
NEWVER := $(V)
override VERSION := $(V)
else
NEWVER := $(VERSION)
endif

# portable in-place edit: 'sed -i.bak' works on both GNU and BSD (macOS) sed
version:
ifneq ($(NEWVER),)
	@sed -i.bak 's/^\(#define V32CC_VERSION \)"[^"]*"/\1"$(NEWVER)"/' inc/v32cc.h && rm -f inc/v32cc.h.bak
	@for f in $(MAN1) $(MAN3) $(ES_MAN1) $(FR_MAN1); do \
	    grep -q '^\.TH .* "v32cc [^"]*"' "$$f" || continue; \
	    case "$$f" in man/es/*) d='$(MANDATE_ES)' ;; man/fr/*) d='$(MANDATE_FR)' ;; *) d='$(MANDATE)' ;; esac; \
	    sed "s/^\(\.TH [^ ]* [^ ]*\) \"[^\"]*\" \"v32cc [^\"]*\"/\1 \"$$d\" \"v32cc $(NEWVER)\"/" "$$f" > "$$f.tmp" || exit 1; \
	    mv "$$f.tmp" "$$f"; \
	done
	@for f in README.md README.es.md README.fr.md; do \
	    [ -f "$$f" ] || continue; \
	    sed '/v32cc --version/s/`[0-9]\{8\}[a-z]*-[A-Za-z0-9._]*`/`$(NEWVER)`/' "$$f" > "$$f.tmp" && mv "$$f.tmp" "$$f"; \
	done
	@sed -i.bak '/The version string is/s/is `[^`]*`/is `$(NEWVER)`/' NOTES.md && rm -f NOTES.md.bak
	@sed -i.bak '/V32CC_VERSION. in .inc\/v32cc.h.) is/s/) is `[^`]*`/) is `$(NEWVER)`/' CHANGES.md && rm -f CHANGES.md.bak
endif
	@echo "v32cc $(VERSION) ($(MANDATE))"

showversion:
	@echo $(VERSION)

clean:
	@rm -rvf $(BUILD) $(BIN) .*.sw[op] *~ core *.zip *.patch ../$(PROJ)-project.zip ../$(PROJ)-project-*.zip
	@find . -name __pycache__ -type d -prune -exec rm -rf {} +

# make release-build: this system's release zip, as the release workflow makes it, tried out; into build/dist. It builds a copy of the sources, so
# bin/ stays as it is. make release-upload: into that release on GitHub, with its checksum (needs gh). For when GitHub has no Mac, for example; on a
# Mac, MAC_ARCH=x86_64 or arm64 is the other kind. See scripts/release-build.sh and scripts/release-upload.sh
.PHONY: release-build release-upload keep-release
release-build:
	@MAKE="$(MAKE)" sh scripts/release-build.sh
release-upload:
	@sh scripts/release-upload.sh $(FILES)
# for make archive: this version's release zips go beside the archive, before `make clean` deletes them
keep-release: | $(filter release-build,$(MAKECMDGOALS))
	@for z in build/dist/v32cc-$(VERSION)-*.zip; do \
	    [ -f "$$z" ] || continue; n=$${z##*/}; \
	    cp -p "$$z" "../$$n.part" && mv -f "../$$n.part" "../$$n" || exit 1; echo "copied ../$$n"; \
	done

# The sources only: no build products (build/, bin/), no bytecode caches, no editor leftovers, no earlier archives,
# no .git. The dotfiles that belong to the repository (.github/, .gitignore, .gitattributes) are included.
# The name carries the date part of the version (V32CC_VERSION), e.g. ../v32cc-project-20261126.zip.
#
archive: keep-release
	@$(MAKE) --no-print-directory clean
	zip -r ../$(PROJ)-project-$(ARCHDATE).zip . -x '.git/*' 'build/*' 'bin/*' 'build-*/*' 'bin-*/*' '__pycache__/*' '*/__pycache__/*' \
	    '*.pyc' '*.zip' '*.patch' '*~' '.*.sw[op]' '*.o' '*.d'
	@echo "wrote ../$(PROJ)-project-$(ARCHDATE).zip"

.PHONY: covtest FORCE all compiler stages driver stagetest hintstest debugtest optexec libc debug vrun check test selfhost memtest molay card \
        difftest realcheck smoke mancheck man-install man-uninstall version showversion install uninstall sysinstall sysuninstall clean archive
