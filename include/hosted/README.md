# ISO C library headers (`--hosted`)

With `--hosted` these headers are searched before the stock Vircon32 ones, and `libc.v32a` (built from `../../libc`)
is linked. Everything is counted in 32-bit words: `char` is a word, `sizeof(int)` is 1, `double` is a 32-bit float,
`long long` is 32 bits. `NULL` is 0 with `--hosted` (unless `--null` says otherwise). Output goes through a hook
(`v32_set_stdout`) and files live in memory (see `stdio.h`), because the console has neither a terminal nor a file system:
the environment that runs the program (an operating system such as v32nix, or a test harness) connects them.
