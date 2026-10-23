# v32cc status snapshot (2026-10-23)

Done: full C front end (stock Vircon dialect + standard C), whole-program
multi-file  linking,  codegen  matching  stock  `compile`  ABI,  unsigned
div/mod,  ROM const  data,  -g (.debug  CSV),  differential tests  (30/34
identical to  stock; 4 intentional  diffs), self-check suite  9/9, v32nix
kernel + tests build and pass.

TODO:  attributes   (naked/noinline/no_yield/used/noreturn),  asm  {&sym}
and    multiple    {}     per    line,    __builtin_frame/return_address,
--yield-points, --warn-error=kind,  #embed, --origin,  __atomic_*, ignore
#texture/#sound, separate compilation  (.v32o/.v32a), switch jump tables,
unsigned->float, register spilling,  peephole, hosted libc, self-hosting,
README/DESIGN/LICENSE. Planned CLI: --asm-syntax selection: default v32as
enhanced  syntax, `--standard`  for classic  `assemble`-compatible output
(user  request;  v32as-project.zip  supplied, not  yet  examined).  Known
limits:  uint8_t etc.  not truncated;  long long  is 32-bit;  RAM assumed
zeroed at  startup. Build:  make -C  src. Tests:  tests/run.py <assemble>
<vrun> <v32cc> <workdir>.
