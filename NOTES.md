# v32cc status snapshot (2026-10-24)

Done: the full C front end (stock Vircon dialect + standard C + GNU bits + #embed), whole-program linking
and separate compilation (`-c`, .v32o, `--archive` .v32a; docs/OBJECT-FORMAT.md), stock-ABI codegen,
`--asm-syntax` (default enhanced: v32as .local labels and label+N; `--standard`: stock `assemble`),
link errors with file:line, attributes (naked/used/noreturn take effect; noinline/no_yield are accepted),
asm {sym}/{&sym} (several per line), __builtin_frame/return_address(0), -g (.debug CSV; `v32as --map`
makes the C-line file for v32sim), #texture/#sound + --rom-xml, __atomic_*/__sync_*/<stdatomic.h>,
jump tables, unsigned<->float, register spilling for binary operations, main(argc,argv) via
v32_main_args and v32_main_exit, ROM const data, unsigned div/mod.
Tests: 11 self-check programs + sep_link/multi_link, each whole/separate/enhanced/cartridge (94 builds),
differential tests against stock (30/34 identical, 4 intentional differences), tools/nixcheck.py
(v32nix: kernel, user programs, 14 tests + tests/bios, all pass).

TODO (in rough order of value):
  * --warn-error=kind, --yield-points, --origin: semantics to be settled (questions at the end of docs/TOOLS.md)
  * {&local} in asm (a stack slot has no label to substitute)
  * register spilling beyond binary operations (assignments, calls, ?: still stop at 11 registers)
  * peephole optimisation belongs in the separate `v32opt` tool
  * hosted libc, self-hosting, DESIGN notes
Null pointers: as in the stock compiler NULL is -1 and a pointer is true when it is not NULL (the stock
headers rely on it); `--null 0` gives the ISO convention (v32nix, --hosted). The constant 0 converted to a
pointer is NULL. Uninitialised globals are 0, so they are NULL only with `--null 0`.
Known limits: uint8_t etc. not truncated; long long is 32-bit; RAM assumed zeroed at start-up.

Build: make -C src.  Tests: tests/run.py <assemble> <vrun> <v32cc> <workdir>  (see README.md).
Test tools: `assemble` (stock, ComputerSoftware/DevelopmentTools/Assembler; SDL.h is only used for the base
path, a 5-line stub header builds it), `vrun` (tools/build-vrun.sh), `packrom`, v32sim, v32as.
