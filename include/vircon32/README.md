# Vircon32 standard headers

`audio.h input.h math.h memcard.h misc.h string.h time.h video.h` are the C headers of the stock Vircon32 tools
(`ComputerSoftware/DevelopmentTools/Data/include`), copied unmodified so that programs written for the stock
`compile` build with v32cc as they are. They are provided under the 3-Clause BSD License (see `LICENSE.md`, the
license of the ComputerSoftware repository they come from).

They are on the default include path, as with the stock compiler. They are *not* ISO C: `strcpy` returns nothing, strings
are `int*`, `memset` returns nothing, `exit()` takes no argument. A program that wants the ISO library uses `--hosted`
(see `include/hosted`), which puts those headers first; `video.h`, `input.h`, `audio.h`, `memcard.h` and `misc.h`
stay available either way. `--freestanding` leaves out both sets.
