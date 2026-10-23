# v32cc status snapshot (2026-10-23)

Done: --asm-syntax (default enhanced = v32as .local labels; --standard = stock
`assemble`),  link errors with file:line,  full C front end (stock Vircon dialect + standard C), whole-program
multi-file  linking,  codegen  matching  stock  `compile`  ABI,  unsigned
div/mod,  separate compilation  (-c, .v32o objects,  --archive .v32a;  see
docs/OBJECT-FORMAT.md),  ROM const  data,  -g (.debug  CSV),  attributes (naked/noinline/no_yield/used/noreturn;  the last three
are accepted only),  asm {sym}/{&sym} (several per line),  __builtin_frame/return_address(0),  differential tests  (30/34
identical to  stock; 4 intentional  diffs), self-check suite  11 tests x whole/separate builds, v32nix
kernel, user programs and all 14 tests build with v32cc alone and pass
(tools/nixcheck.py); main(argc,argv) via v32_main_args, v32_main_exit hook.

TODO:  {&local} in asm (not  addressable as a label),  --yield-points, --warn-error=kind,  #embed, --origin,  __atomic_*, ignore
#texture/#sound, switch jump tables,
unsigned->float, register spilling,  peephole, hosted libc, self-hosting,
README/DESIGN/LICENSE.  Wishes for v32as and the other tools: docs/TOOLS.md
(label+constant operands now used: enhanced syntax, t_romoff).  Known
limits:  uint8_t etc.  not truncated;  long long  is 32-bit;  RAM assumed
zeroed at  startup. Build:  make -C  src. Tests:  tests/run.py <assemble>
<vrun> <v32cc> <workdir>.

Test tools: `assemble` (stock, ComputerSoftware/DevelopmentTools/Assembler;
SDL.h is only used for the base path, a 5-line stub header builds it) and
`vrun` (tools/build-vrun.sh).  `v32as --standard` gives identical VBINs.
