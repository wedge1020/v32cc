[English](README.md) | **Español** | [Français](README.fr.md) <!-- langlinks -->

# v32cc

Un compilador de C para la consola de fantasía [Vircon32](https://www.vircon32.com), escrito en C. Ocupa el lugar de la
herramienta `compile` de serie: lee el dialecto de C de Vircon32 que lee el compilador de serie, y mucho más del C estándar
que va más allá, y escribe ensamblador para `v32as` o para el `assemble` de serie. Los programas escritos para el
compilador de serie se compilan sin cambios, con las cabeceras de serie.

**Guía de usuario:** [docs/USAGE.es.md](docs/USAGE.es.md): instalación, un primer cartucho, proyectos de varios archivos,
indicaciones de cartucho, la biblioteca de C, depuración y portado desde el compilador de serie. **Todas las opciones:**
`man v32cc` ([man/man1/v32cc.1](man/man1/v32cc.1)).

`v32cc --version` imprime `20270101-release`. La versión se define una sola vez, como `V32CC_VERSION` en `inc/v32cc.h`; `make version VERSION=...`
la estampa en las páginas de manual y en estos documentos.

Los demás documentos a los que enlaza este archivo (`docs/*.md`, `NOTES.md`, `CHANGES.md`) permanecen en inglés, igual que
las páginas de manual de `man/man3`; la traducción cubre este README, la guía de usuario y las páginas de manual de las
cuatro herramientas (`man/es/man1`).

---

## Contenido

- [Primeros pasos](#primeros-pasos)
- [En qué se diferencia v32cc del compilador de serie](#en-qué-se-diferencia-v32cc-del-compilador-de-serie)
- [Qué hace](#qué-hace)
- [Límites conocidos](#límites-conocidos)
- [El compilador como una cadena de procesos](#el-compilador-como-una-cadena-de-procesos)
- [Páginas de manual](#páginas-de-manual)
- [Pruebas](#pruebas)
- [Versiones publicadas](#versiones-publicadas)
- [Más documentación](#más-documentación)

---

## Primeros pasos

### Desde una versión publicada

Descargue el zip de su sistema desde la página de Releases del proyecto y descomprímalo en su carpeta `v32tools` de Vircon32
(`/usr/local/Vircon32/v32tools`, o `C:\Program Files\Vircon32\v32tools` en Windows), la que contiene las DevTools de serie.
Todo lo que añade lleva el nombre de v32cc, de modo que convive con v32as, v32lua y las demás herramientas (paquetes como la
colección v32tools o las ExtendedDevTools de Vircon32 pueden instalarlas todas juntas). El zip contiene:

```
v32tools/
    v32cc[.exe]
    include/v32cc/          headers: freestanding (stdint.h, ...), hosted/ (the C library), vircon32/ (the stock headers)
    library/v32cc/          libc.v32a, libc-std.v32a, libc-v32nix.v32a, libc-v32nix-std.v32a
    docs/v32cc/             this README, docs/*.md, and the man pages under man/man1 and man/man3
```

v32cc encuentra sus cabeceras y bibliotecas junto a sí mismo, así que la carpeta puede estar en cualquier sitio; póngala en
su `PATH`. Para leer el manual, `man -l docs/v32cc/man/man1/v32cc.1`, o añada `docs/v32cc/man` a `MANPATH`.

Para ensamblar necesita además `v32as` (un proyecto aparte, y el destino por defecto) o el `assemble` de serie (con
`--standard`), y las DevTools de serie (`packrom`, `png2vircon`, `wav2vircon`) para crear cartuchos.

### Desde el código fuente

Solo hacen falta un compilador de C99 y `make` (también sirve CMake 3.13+):

```
make                    # bin/v32cc and the C library (bin/lib/libc*.v32a); runs in place, no install needed
make check              # the cheap self-test (needs python3; no console or stock tools)
make install            # ~/.local/lib/v32cc, a link in ~/bin, man pages in ~/.local/share/man
make sysinstall         # /usr/local/bin/v32cc, headers and libraries under /usr/local/Vircon32/v32tools (may need sudo)

cmake -S . -B build-cmake && cmake --build build-cmake      # the same with CMake
```

El comentario de cabecera del Makefile enumera todos los objetivos; se pueden fijar `PREFIX`, `VROOT`, `MANDIR` y `DESTDIR`
para empaquetar. `DEST_LANG=en|es|fr` (por omisión `en`) elige el idioma de los documentos y de las páginas de manual de la
sección 1 que instalan `make install` y `make sysinstall`, con sus nombres habituales: `make sysinstall DEST_LANG=es`. Lo que no
tiene traducción se instala en inglés; las páginas de la biblioteca (sección 3) existen solo en inglés.

### Un primer programa

```
v32cc game.c -o game.asm                 # one step, like `compile`
v32as game.asm                           # -> game.vbin

v32cc --standard game.c -o game.asm      # or assembly for the stock assembler
assemble game.asm -o game.vbin

v32cc -c a.c; v32cc -c b.c               # separate compilation: a.v32o, b.v32o
v32cc a.v32o b.v32o libx.v32a -o game.asm
```

Añada líneas `#title "My Game"` y `#texture "sprites.png"` al código fuente y `--rom-xml game.xml` a la línea de órdenes, y
v32cc escribirá también la definición de ROM para `packrom` y los scripts `Make.sh` / `Make.bat` que construyen el
cartucho completo. Véase [docs/USAGE.es.md](docs/USAGE.es.md). Una carpeta que falte en la ruta de una salida (`-o obj/game.asm`, `--rom-xml out/game.xml`, `-MF`) se crea.

## En qué se diferencia v32cc del compilador de serie

* **C estándar.** `static`, `unsigned`, `volatile`, `inline`, el operador `?:`, expresiones en `#if` / `#elif`, funciones
  variádicas, estructuras y uniones pasadas y devueltas por valor, inicializadores designados, literales compuestos,
  `_Static_assert`, `_Generic`, `<stdatomic.h>` y extensiones de GNU (expresiones de sentencia, `__attribute__`,
  designadores de rango, definiciones K&R). Lo que se cubre de C89 a C23 está en [docs/CONFORMANCE.md](docs/CONFORMANCE.md).
* **Muchos archivos.** Varios fuentes en una sola orden, o compilación separada en objetos `.v32o` y archivos `.v32a` con
  archivos de dependencias (`-MD`). El enlazado elimina el código muerto e informa de símbolos indefinidos, duplicados y con
  `const` incoherente, con archivo y línea.
* **Indicaciones de cartucho.** `#title`, `#version`, `#texture`, `#sound` en el código fuente; `--rom-xml` escribe la
  definición de ROM de `packrom` y `--build-scripts` los scripts (`Make.sh`, `Make.bat`, un `Makefile`) que convierten los recursos (PNG y WAV, u otros formatos con MEDIAtoVIRCON) y empaquetan el cartucho.
* **Mapas de baldosas.** `#tilemap LEVEL "level.tmx"` convierte una capa de un mapa de Tiled en el array `LEVEL[y][x]` en la ROM,
  con `LEVEL_WIDTH`, `LEVEL_HEIGHT` y el tamaño de baldosa como macros; sin paso de conversión. También vale un `.vmap` ya
  convertido: `"ground.vmap" WIDTH [HEIGHT]` ([docs/USAGE.es.md](docs/USAGE.es.md), sección 4).
* **Música y efectos de sonido desde un archivo `.tone`.** `#tone tunes "music.tone"` añade V32SYNTH: instrumentos,
  canciones y efectos escritos en MML que un pequeño reproductor toca nota a nota en la SPU (`synth_play(tunes_theme)`,
  `synth_update()` en cada fotograma), unos pocos KB en lugar de largas grabaciones VSND ([docs/SYNTH.md](docs/SYNTH.md)).
* **Indicaciones para el optimizador.** v32cc no optimiza. `-O1` y superiores (o `--emit-hints`) anotan el ensamblador con lo
  que el compilador sabe, para el optimizador independiente `v32opt`; el código fuente puede pedir más con `#pragma unroll`,
  `inline` y `__attribute__((always_inline, hot, cold))` ([docs/HINTS.md](docs/HINTS.md)).
* **Una biblioteca de C** (`--hosted`) y una capa POSIX para programas bajo v32nix (más abajo).
* **Información de depuración** para `v32sim` (`-g`), tipos de aviso, dos dialectos de ensamblador.

Se conserva del compilador de serie: las cabeceras de serie, sin modificar y en la ruta por defecto; los bloques
`asm { "..." }`; los archivos de datos `embedded`; la convención de llamada y el código de arranque de serie; `NULL` vale -1 y
un puntero es verdadero cuando no es `NULL` (`--null 0` lo cambia, `--hosted` usa 0). Se acepta toda opción del `compile` de
serie.

**Sustituye al compilador de serie.** Ejecutado como `compile` (un enlace o una copia con ese nombre) o con `--stock-mode`,
v32cc compila lo que compila el compilador de serie, y los programas se comportan igual: adopta la línea de órdenes, la
salida y el dialecto del compilador de serie allí donde difieren de C (`Texture* a, b` declara dos punteros, las estructuras
se comparan con `==`, las globales pueden tener inicializadores en tiempo de ejecución, `>>` es lógico, las constantes de
coma flotante se redondean como las escribe el compilador de serie, ...). Los scripts de compilación existentes funcionan
entonces sin cambios, y ya no hace falta el `compile` de serie ([docs/USAGE.es.md](docs/USAGE.es.md), sección 7, tiene la
tabla completa). Con su propio nombre, v32cc compila C, sin cambios, para los proyectos construidos sobre él.

`make realcheck` lo comprueba contra el compilador de serie (busca una copia de ComputerSoftware junto al árbol, o la clona,
y compila las herramientas de serie): los programas de prueba del propio compilador de serie se ejecutan de forma idéntica,
salvo uno que guarda direcciones de funciones, que difieren porque el código se dispone de otra manera. `make realcheck
CORPUS=1` repite los scripts de compilación de vircon32/ConsoleSoftware y vircon32/CommunityContent: los 75 programas que
compila el compilador de serie se compilan en el modo sustituto, y los 69 que se ejecutan como programas de cartucho emiten
exactamente los mismos comandos de GPU y SPU durante 240 fotogramas.

## Qué hace

* El dialecto de serie, las construcciones de C que van más allá (arriba) y `#embed`.
* Enlazado de programa completo con eliminación de código muerto, o **compilación separada** en objetos `.v32o` y archivos
  `.v32a` ([docs/OBJECT-FORMAT.md](docs/OBJECT-FORMAT.md)).
* Dos dialectos de ensamblador: el predeterminado (mejorado) usa características de `v32as` (etiquetas `.local`, operandos
  `label+N`); `--standard` escribe solo lo que lee el `assemble` de serie. Ambos se ensamblan en programas idénticos.
* Tablas de saltos para `switch` densos, acceso con desplazamiento constante a datos de la ROM, conversiones sin signo y de
  coma flotante, volcado de registros para expresiones profundas, `__atomic_*` / `__sync_*` y `<stdatomic.h>`.
* `-g` escribe marcadores `;@src` / `;@var` / `;@scope` en el ensamblador ([docs/DEBUG.md](docs/DEBUG.md)) y los archivos
  `FILE.asm.debug` (`asmfile,asmline,cfile,cline[,function]`) y `FILE.asm.sym` al estilo de serie; `v32as -g` los convierte
  en el archivo de direcciones a líneas de C que lee `v32sim`.
* Una **biblioteca de C** (`--hosted`): `string.h ctype.h stdlib.h stdio.h math.h time.h setjmp.h errno.h assert.h` y más,
  compilada por el propio v32cc en un archivo. La consola no tiene terminal ni sistema de archivos, así que `stdout` pasa por
  un gancho y los archivos viven en memoria (véase [inc/hosted/README.md](inc/hosted/README.md)), además, para programas en
  la consola, un terminal de texto, curses, archivos en tarjeta de memoria y `scanf` (mismo archivo). Bajo un sistema
  operativo la biblioteca tiene una **capa POSIX** (llamadas al sistema a través de la puerta del núcleo;
  [docs/POSIX.md](docs/POSIX.md)). `<v32arena.h>` es un asignador de arenas experimental ([docs/ARENA.md](docs/ARENA.md)),
  y `<v32tlsf.h>` un montón experimental de tiempo constante que `--malloc=tlsf` pone detrás de `malloc`/`free`
  ([docs/TLSF.md](docs/TLSF.md)). `--long-long=64` hace que `long long` sea de 64 bits ([docs/LONGLONG.md](docs/LONGLONG.md)).
* **Dos variantes de la biblioteca.** `libc.v32a` (y `libc-std.v32a` para `--standard`) es para la consola desnuda: curses
  dibuja en la pantalla de `v32term`. `libc-v32nix.v32a` (y `-std`) es para programas ejecutados bajo el núcleo v32nix: la
  misma biblioteca sin el terminal, con curses escribiendo secuencias de escape de direccionamiento del cursor en un tty y
  leyéndolo mediante termios. Se selecciona con `--hosted-libc=v32nix`; no hay conmutador en tiempo de ejecución. `make`
  construye las cuatro.
* **Autoalojamiento**: v32cc compilado por v32cc se ejecuta en la consola (en el emulador) y compila archivos C en los mismos
  objetos que la compilación en el anfitrión (`tests/selfhost.py`).
* Los avisos tienen tipos (`--list-warnings`): `--warn-error` o `--warn-error=kind,-kind`, `-Wkind`, `-Wno-kind`.
  `--yield-points[=N]` inserta comprobaciones de expropiación para un planificador (entrada de función, saltos hacia atrás de
  bucles; `no_yield` lo excluye).
* Convenciones para código de sistema operativo: `main(argc, argv)` rellenado por un gancho `v32_main_args`,
  `v32_main_exit(status)`, función de entrada `-e`, conservación de símbolos `-k`, `--data-base`, `--data-after-text`,
  `--asm-objects` (enlazar con módulos escritos a mano mediante `v32as -C`) y `--ffi-c-heap` para C llamado desde v32lua.

`v32cc --help` enumera todas las opciones.

## Límites conocidos

* Todo tipo es una palabra de 32 bits, de modo que `sizeof(char) == sizeof(int) == sizeof(long long) == sizeof(double) == 1`;
  `long long` es de 32 bits y `double` es un flotante de 32 bits.
* Un `char` simple es una palabra completa y no se desborda cíclicamente (`signed char`, `unsigned char`, `short`,
  `unsigned short` y `int8_t`..`uint16_t` sí lo hacen, pero siguen ocupando una palabra).
* El código de arranque pone a cero las variables globales, como dice C, sea lo que sea lo que una BIOS dejó en la RAM (`--no-clear-globals` lo quita; con `--data-after-text` y `--pic-data` lo hace el cargador). La división por cero provoca una excepción en la CPU.
* No se admiten, con un diagnóstico: `asm` a nivel de archivo, `goto` calculado y direcciones de etiquetas (`&&label`).
  `_Alignas` se comprueba y se ignora (todo objeto es un número entero de palabras).
* La biblioteca de C no tiene detrás una consola ni un sistema de archivos reales, salvo que el entorno los proporcione.

[NOTES.md](NOTES.md) tiene la lista completa y la lista de tareas pendientes.

## El compilador como una cadena de procesos

`make stages` construye además `v32cpp`, `v32cc1` y `v32ld` (preprocesador, front end + generador de código, enlazador) a
partir de los mismos fuentes, y `make driver` construye `bin/v32cc-driver`, que tiene la línea de órdenes de `v32cc` y los
ejecuta como procesos: `v32cpp -E x.c | v32cc1 -c - -o x.v32o`, y luego `v32ld`. `-` es la entrada estándar, `-o -` la
salida estándar, `-E` escribe marcadores `# line "file"`, `--stats` imprime el uso de memoria. Véase
[docs/STAGES.md](docs/STAGES.md). Los zips de las versiones publicadas llevan solo el `v32cc` todo en uno.

## Páginas de manual

`man/man1` contiene las páginas de manual de las herramientas (`v32cc`, `v32cpp`, `v32cc1`, `v32ld`) y `man/man3` las de la
biblioteca y las cabeceras de Vircon32; las traducciones al español de las primeras están en `man/es/man1`. Lea una dentro
del árbol con `man -l man/man1/v32cc.1` (o `man -l man/es/man1/v32cc.1`); `make man-install` (o `make install`, que usa
`~/.local/share/man`, o `make sysinstall`, que usa `$(PREFIX)/share/man`) las instala; `make mancheck` las revisa.
Las páginas de la sección 1 también están en español (`man/es/man1`) y en francés (`man/fr/man1`); `make install DEST_LANG=es`
instala esas con los nombres habituales.

## Pruebas

```
make check                                    # cheap, no console needed: the compiler, link diagnostics, stages, hints, debug info, man pages
make test                                     # tests/run.py + tests/linkerr.py (needs the stock `assemble` and `vrun`)
tests/run.py ASSEMBLE VRUN V32CC WORKDIR      # self-checking programs: whole-program and separate builds
V32_AS=bin/v32as ...                          # also builds everything in the enhanced syntax
V32_SIM, V32_PACKROM, V32_BIOS ...            # also runs each test as a cartridge in v32sim
tests/linkerr.py V32CC WORKDIR                # link diagnostics, ROM definition output
tests/outdirs.py V32CC WORKDIR                # missing output folders are created
tools/nixcheck.py --nix DIR --sdk DIR ...     # builds and tests v32nix with v32cc alone (python3 tools/nixcheck.py --help)
tests/selfhost.py V32CC V32AS VRUN WORKDIR    # the compiler, built by itself, compiles its own sources on the console
make realcheck [CS=DIR] [CORPUS=1]            # the stock compiler's own tests (and with CORPUS=1 the official and community games) through both compilers
tests/difftest.py STOCKBIN VRUN V32CC WORKDIR tests/stock/*.c   # your own programs against the stock compiler (needs its `compile`)
scripts/smoke_test.sh bin/v32cc inc bin/lib   # the release smoke test: the zip layout, every library, separate builds
```

`make test` acepta `ASSEMBLE=`, `VRUN=` y `V32AS=` (véase el Makefile). `ASSEMBLE` es el `assemble` de serie (se compila sin
SDL si se sustituye `SDL.h` por un stub, pues solo lo usa para la ruta base) y `VRUN` es el `vrun` de v32sim
(`tools/oracle/bin/vrun`, un envoltorio sobre su único ejecutor sin interfaz gráfica `v32orun`; v32cc no mantiene ejecutor
propio): `make vrun CS=/path/to/ComputerSoftware` construye las herramientas oráculo de v32sim, entre ellas el `assemble` y el
`compile` de serie, mediante `V32SIM_HOME` (por defecto `../v32sim`, luego `../v32sim-project`, `~/.local/lib/v32sim`,
`~/share/v32sim`). El Makefile fija `PYTHONDONTWRITEBYTECODE`, de modo que ejecutar las pruebas no deja ningún
`__pycache__`.

## Versiones publicadas

Las versiones se construyen con GitHub Actions (`.github/workflows/release-builds.yml`, lanzado a mano desde la pestaña
Actions): la biblioteca de C se construye y se ejecuta `make check` una vez en Linux; después se compila el compilador para
Windows, macOS y Linux (x86_64, arm64, Raspberry Pi) y, si tienen éxito, OpenBSD y Haiku. Cada compilación nativa ejecuta
`scripts/smoke_test.sh` desde la estructura del zip y debe escribir byte por byte la misma salida que la compilación de
Linux. Una ejecución `release` crea un borrador de versión con los zips, `SHA256SUMS.txt` y el texto de
`.github/release-notes.md`. `.github/workflows/ci.yml` ejecuta las comprobaciones baratas en cada push.

**Zips de publicación en tu propio ordenador.** `make release-build` crea el zip de publicación de este sistema, lo
prueba y lo deja en `build/dist/`, como el flujo de trabajo de publicación; `make release-upload` lo añade a la
versión publicada en GitHub, con su suma de comprobación (pregunta antes, y necesita `gh`). Sirve para cuando GitHub
no tiene un Mac libre: los zips de macOS del flujo de trabajo son opcionales. En un Mac, `MAC_ARCH=x86_64` o `arm64`
crea el del otro tipo. `make archive` también copia estos zips a `../`.

Para sacar una versión: `make version VERSION=YYYYMMDD` (sin `-dev`; `V=` sigue valiendo), añada la entrada a CHANGES.md, haga
commit, ejecute el flujo de trabajo con `build_type: release`, revise el borrador, publíquelo; después
`make version VERSION=<siguiente>-dev`. `make version` sin más vuelve a sellar en todas partes la versión actual del encabezado. `make archive` (que limpia antes) escribe
las fuentes en `../v32cc-project-YYYYMMDD.zip`, siendo la fecha la de la versión.

## Más documentación

* [docs/USAGE.es.md](docs/USAGE.es.md): la guía de usuario.
* [docs/DESIGN.md](docs/DESIGN.md): cómo funciona el compilador, la ABI y las decisiones que hay detrás.
* [docs/CONFORMANCE.md](docs/CONFORMANCE.md): qué cubren el lenguaje y la biblioteca, y en qué difieren de los estándares de C y de las herramientas de serie.

El README, `docs/USAGE.md` y las páginas de manual de la sección 1 (`man/man1`) también están en español y en francés (`README.es.md`, `README.fr.md`, `docs/USAGE.es.md`, `docs/USAGE.fr.md`, `man/es/man1`, `man/fr/man1`). Los demás documentos de `docs/` (notas de diseño, conformidad, formatos) y las páginas de manual de la biblioteca (sección 3) existen solo en inglés.
* [docs/HINTS.md](docs/HINTS.md): `-O1` / `--emit-hints`, los comentarios `;@` que indican a `v32opt` la convención de llamada, qué palabras del marco tienen su dirección tomada y qué accesos son volátiles; también lo que el código fuente pide al optimizador (`#pragma unroll` / `nounroll`, `inline`, `__attribute__((always_inline, hot, cold))`).
* [docs/OBJECT-FORMAT.md](docs/OBJECT-FORMAT.md): objetos, archivos y cómo funciona el enlazado.
* [docs/TOOLS.md](docs/TOOLS.md): qué necesita v32cc de `v32as`, `v32sim`, `V32DOS`, `v32nix`, `v32lua`, y qué les da.
* [docs/POSIX.md](docs/POSIX.md): la capa POSIX, y curses en el cartucho y en v32nix.
* [docs/ARENA.md](docs/ARENA.md): `<v32arena.h>`, un asignador de arenas experimental para programas (y para el C que hay tras la FFI de v32lua).
* [docs/TLSF.md](docs/TLSF.md): `<v32tlsf.h>` y `--malloc=tlsf`, un montón experimental de tiempo constante con `free` comprobado.
* [docs/LONGLONG.md](docs/LONGLONG.md): `--long-long=64`, un `long long` experimental de 64 bits, y qué más separa a v32cc de C99.
* [docs/MEMORY.md](docs/MEMORY.md), [docs/STAGES.md](docs/STAGES.md), [docs/DEBUG.md](docs/DEBUG.md): uso de memoria del compilador, la cadena de tres etapas, la salida de depuración de `-g`.
* [NOTES.md](NOTES.md): estado actual, límites conocidos y lista de tareas pendientes. [CHANGES.md](CHANGES.md): el historial fechado, lo más reciente primero.

Publicado bajo la licencia de [LICENSE](LICENSE). Las cabeceras de serie de Vircon32 en `inc/vircon32` están bajo su propia
licencia (BSD de 3 cláusulas, `inc/vircon32/LICENSE.md`).
