[English](USAGE.md) | **Español**

# Uso de v32cc: de un archivo `.c` a un cartucho

Esta página recorre las tareas de todos los días: instalar el compilador, construir un primer cartucho, dividir un
proyecto en varios archivos, describir el cartucho desde el código fuente, usar la biblioteca de C, depurar y optimizar, y
pasar un programa desde el `compile` de serie. Supone que usted conoce C y la cadena de herramientas de serie
(`compile` -> `assemble` -> `packrom`). Todas las órdenes de aquí se han ejecutado; la salida mostrada es real.

Los detalles están en otra parte: la lista completa de opciones es `v32cc --help` y [`man v32cc`](../man/man1/v32cc.1);
el dialecto y sus desviaciones respecto a ISO C están en [CONFORMANCE.md](CONFORMANCE.md); la biblioteca de C es
[`man v32cc-libc`](../man/man3/v32cc-libc.3) y [`inc/hosted/README.md`](../inc/hosted/README.md). Esos documentos, y el
resto de los de `docs/`, siguen en inglés; las traducciones de las páginas de manual de las herramientas están en
[`man/es/man1`](../man/es/man1/v32cc.1).

---

## 1. Instalación

### Desde un zip de versión publicada

Descomprima el zip en la carpeta de herramientas de Vircon32, de modo que obtenga:

```
v32tools/
    v32cc            (v32cc.exe on Windows)
    include/v32cc/   the headers: stock Vircon32 (vircon32/), freestanding, and the C library's (hosted/)
    library/v32cc/   libc.v32a  libc-std.v32a  libc-v32nix.v32a  libc-v32nix-std.v32a
    docs/v32cc/      this guide, the design notes, the man pages
```

Ponga `v32tools` en su `PATH` (o llame a `v32cc` por su ruta) y compruebe:

```bash
v32cc --version
```

La estructura del zip es la de la carpeta `v32tools`, y todo archivo que añade lleva el nombre de v32cc (`include/v32cc/`,
`library/v32cc/`, `docs/v32cc/`), de modo que se descomprime junto a v32as, v32lua y las demás herramientas sin tocar las
suyas. Los paquetes de herramientas de Vircon32 (la colección v32tools, o las ExtendedDevTools de Vircon32) pueden
instalarlo junto con ellas; no sustituye al `compile` de serie a menos que lo enlace con ese nombre (sección 7).

El compilador no necesita ninguna variable de entorno ni opción para encontrar sus cabeceras y su biblioteca: las busca
junto a su propio ejecutable (tras seguir los enlaces simbólicos). Se puede mover la carpeta entera sin problema.

### Cómo encuentra el compilador sus archivos

Relativo al directorio `<dir>` que contiene el ejecutable, y luego a las ubicaciones fijadas al compilar
(`V32CC_INCDIR`, `V32CC_LIBDIR`; la compilación por defecto usa `/usr/local/Vircon32/v32tools/include/v32cc` y `.../library/v32cc`):

| Se busca | en, por este orden |
|---|---|
| cabeceras | `<dir>/inc`, `<dir>/../inc`, directorio de cabeceras incorporado, `<dir>/../Vircon32/v32tools/include/v32cc`, `<dir>/include/v32cc` |
| lo mismo, con `--hosted` | cada una de ellas seguida de `/hosted` |
| lo mismo, salvo con `--freestanding` | cada una de ellas seguida de `/vircon32` (las cabeceras de serie) |
| archivos de biblioteca (`--hosted`) | `<dir>/lib`, `<dir>/../lib`, directorio de bibliotecas incorporado, `<dir>/../Vircon32/v32tools/library/v32cc`, `<dir>/library/v32cc` |

Así que todas estas disposiciones funcionan, y son las que produce la compilación:

| Disposición | Compilador | Cabeceras | Biblioteca |
|---|---|---|---|
| en el árbol de fuentes (`make`) | `bin/v32cc` | `inc/` | `bin/lib/` |
| `make install` | `~/.local/lib/v32cc/bin/v32cc`, enlazado desde `~/bin/v32cc` | `~/.local/lib/v32cc/inc/` | `~/.local/lib/v32cc/bin/lib/` |
| `make sysinstall`, `cmake --install` (Unix) | `/usr/local/bin/v32cc` | `/usr/local/Vircon32/v32tools/include/v32cc/` | `/usr/local/Vircon32/v32tools/library/v32cc/` |
| zip de versión publicada, instalación con CMake en Windows | `v32tools/v32cc[.exe]` | `v32tools/include/v32cc/` | `v32tools/library/v32cc/` |

`-I dir` añade al principio de la ruta de cabeceras; `--nostdinc` la elimina entera.
Las cabeceras de serie de Vircon32 (`video.h`, `input.h`, ...) están en la subcarpeta `vircon32/` y están en la ruta por
defecto, de modo que `#include "video.h"` funciona igual que con el compilador de serie. `-MD` (sección 3)
lista lo que se leyó realmente; `-v` solo imprime `compiling archivo.c` por cada fuente.

### Desde el código fuente

Necesita un compilador de C99 y `make`; nada más (el analizador léxico y el sintáctico están escritos a mano; Python 3 solo
para las pruebas).

```bash
make                 # bin/v32cc, and the C library: bin/lib/libc.v32a, libc-std.v32a, libc-v32nix.v32a, libc-v32nix-std.v32a
make check           # the cheap self-test (needs python3, no console)
make install         # into ~/.local/lib/v32cc, a link in ~/bin, man pages in ~/.local/share/man
make sysinstall      # system-wide, may need sudo: /usr/local/bin, /usr/local/Vircon32/v32tools/..., docs and man pages
```

`make sysinstall DEST_LANG=es` (o `fr`; por omisión es `en`) instala los documentos y las páginas de manual de la sección 1 en español (o
en francés) con sus nombres habituales; lo que no está traducido se instala en inglés.

`make sysinstall PREFIX=/opt` (o `VROOT=`, `MANDIR=`, `DESTDIR=`) cambia los lugares; los directorios de cabeceras y de
bibliotecas se compilan dentro del binario como respaldo, así que el Makefile lo reconstruye cuando cambian. Un `make`
limpio tarda unos segundos.

Con CMake (la misma disposición; en Windows se instala bajo `v32tools/` como en el zip):

```bash
cmake -S . -B build-cmake            # MSYS2/MinGW: add -G "MSYS Makefiles"; not in ./build, which the Makefile owns
cmake --build build-cmake
cmake --install build-cmake          # --prefix DIR or -DCMAKE_INSTALL_PREFIX=DIR to choose where
```

Las páginas de manual se instalan con cualquiera de los dos; léalas desde el árbol con `man -l man/man1/v32cc.1`.

### Qué más necesita

`v32cc` escribe ensamblador, así que necesita un ensamblador: **`v32as`** (por defecto; entiende todo lo que escribe `v32cc`)
o el `assemble` de serie (entonces añada `--standard`). Para crear un cartucho necesita `packrom`, y para imágenes y sonidos
`png2vircon` y `wav2vircon`, todos de las herramientas de serie de Vircon32. Opcionales: `v32opt` (optimizador, sección 6) y
`v32sim` (depurador, sección 6).

---

## 2. Un primer programa

`hello.c`, con las cabeceras de serie:

```c
// hello.c -- Hello, Vircon32
#include "video.h"
#include "time.h"

int main( void )
{
    while( 1 )
    {
        clear_screen( color_black );
        print_at( 100, 100, "Hello from v32cc!" );
        end_frame();
    }
    return 0;
}
```

### Con v32as

```bash
v32cc hello.c -o hello.asm --rom-xml hello.xml --no-build-scripts
v32as hello.asm                       # -> hello.vbin
packrom hello.xml -o hello.v32        # -> the cartridge
```

`--rom-xml` escribe la definición de ROM que lee `packrom`. Podría escribirla a mano, pero `packrom` exige los elementos
`<textures>` y `<sounds>`, aunque estén vacíos, y `v32cc` los escribe:

```xml
<?xml version="1.0" encoding="UTF-8" standalone="no" ?>
<rom-definition version="1.0">
    <rom type="cartridge" title="hello" version="1.0" />
    <binary path="hello.vbin" />
    <textures>
    </textures>
    <sounds>
    </sounds>
</rom-definition>
```

Sin `--no-build-scripts`, `--rom-xml` escribe también `Make.sh` y `Make.bat` junto al código fuente y una segunda
definición, `helloOpt.xml` (sección 4). Los he omitido para mantener pequeño el ejemplo.

### Con el ensamblador de serie

El `assemble` de serie solo lee la sintaxis de serie, así que pídala:

```bash
v32cc --standard hello.c -o hello.asm --rom-xml hello.xml --no-build-scripts
assemble hello.asm                    # -> hello.vbin
packrom hello.xml -o hello.v32
```

La salida por defecto («mejorada») y la de `--standard` se ensamblan en el programa idéntico: los dos `hello.vbin` (728 bytes)
y los dos `hello.v32` (856 bytes) resultaron iguales al compararlos. `--asm-syntax=enhanced` y `--asm-syntax=standard` son las
formas largas.

### Ejecutarlo

Cargue `hello.v32` en cualquier emulador de Vircon32. Para comprobarlo desde un script, el ejecutor sin interfaz gráfica de
v32sim trabaja con los mismos archivos:

```bash
v32orun --bios StandardBios.v32 --cart hello.v32 -f 700 -g | grep 'pt=(100,100)' | head -1
# F250 GPU DrawRegion tex=-1 reg=72 pt=(100,100) ... SCREEN=(100.00,100.00 10.00x20.00)
```

(`reg=72` es `H`; la pantalla de arranque de la BIOS dura los primeros 250 fotogramas.)

Otras opciones que conviene conocer desde el primer día: `-o` da nombre a la salida (por defecto: la primera entrada con
`.asm`; `-o -` es la salida estándar; una carpeta que falte en la ruta se crea, así que `-o obj/game.asm` funciona en un árbol recién creado, igual que `--rom-xml`, `-MF` y los demás archivos de salida); `-b` construye una BIOS en lugar de un cartucho (hay que definir `error_handler()`);
`-E` solo preprocesa; `-v` nombra cada entrada al compilarla; `--stats` imprime tamaños y uso de memoria; `--help` lo
enumera todo.

### Avisos

```bash
v32cc -Wall w.c -o w.asm
```
```
w.c:6:16: warning: 'x' is used uninitialized [-Wuninitialized]
w.c:3:9: warning: unused variable 'unused' [-Wunused-variable]
w.c:1:5: warning: control reaches the end of non-void function 'f' [-Wmissing-return]
w.c:8:25: warning: 'long long' is a 32-bit word on Vircon32 [-Wlong-long]
```

Cada aviso tiene un tipo: `-Wkind` / `-Wno-kind` lo activan o desactivan, `--warn-error` (todos) o `--warn-error=kind,-kind`
convierten algunos en errores, `-w` los silencia todos, `--list-warnings` enumera los tipos y cuáles están desactivados por
defecto. `-Wall` y `-Wextra` son lo mismo y activan los cuatro tipos de comprobación anteriores y `tag-as-type` (una etiqueta de struct usada como nombre de tipo, sección 7).

---

## 3. Proyectos con varios archivos

### Objetos, archivos, enlazado

`-c` compila cada fuente en un objeto (`.v32o`) sin enlazar; el enlazador es el propio `v32cc`, que acepta fuentes, objetos
y archivos (`.v32a`) en cualquier mezcla, reconocidos por su contenido:

```bash
v32cc -c main.c                                  # -> main.v32o
v32cc -c util.c                                  # -> util.v32o
v32cc --archive -o libutil.v32a util.v32o        # pack objects into an archive
v32cc main.v32o libutil.v32a -o prog.asm         # link: -> prog.asm
v32as prog.asm
```

El enlace conserva solo lo que es alcanzable desde `main` (o desde la función indicada con `-e`). `--archive` corta antes
cada objeto en las piezas que pueden enlazarse por separado, de modo que un programa que llama a una función de una
biblioteca obtiene esa función y lo que necesita. Los miembros de un archivo solo se incorporan cuando definen algo que
hace falta. Para conservar algo que nadie llama, use `-k name` (o `-k 'PREFIX*'`, entre comillas) o
`__attribute__((used))`, y vea qué ha sobrevivido con `--print-kept`:

```bash
v32cc main.c util.c -k 'util_*' --print-kept -o prog.asm
```
```
# v32cc symbols v1: kind,name,address,words,cfile,cline
F,end_frame,@__function_end_frame,0,.../inc/vircon32/time.h,174
F,clear_screen,@__function_clear_screen,0,.../inc/vircon32/video.h,453
F,main,@__function_main,0,main.c,4
F,util_a,@__function_util_a,0,util.c,1
F,util_b,@__function_util_b,0,util.c,2
F,util_unused_c,@__function_util_unused_c,0,util.c,3
# rodata-words 0
```

`--keep-data` conserva todas las variables globales, `--allow-undefined` deja que el enlace termine con una llamada a una
etiqueta que debe proporcionar el paso del ensamblador.

Reglas que conviene recordar:

* Las opciones que afectan al análisis y a la generación de código (`-I -D -U --hosted --freestanding --null --standard --long-long= --malloc= -g --yield-points -O --emit-hints`)
  pertenecen al paso `-c`; las opciones de enlace (`-b -e -k --data-base --keep-data --allow-undefined`) pertenecen al enlace.
  `--hosted` se da de nuevo en el enlace, que es donde se añade la biblioteca. `-g` y `--emit-hints` van a ambos pasos.
* Un objeto registra la sintaxis de ensamblador para la que se compiló: un objeto mejorado no puede enlazarse en un programa
  `--standard`. Los objetos están ligados a la versión del compilador que los escribió; reconstruya tras actualizar.
* Los archivos nombrados por `embedded` y `#embed` se leen al enlazar desde la ruta registrada al compilar el objeto:
  mantenga el directorio de trabajo, o use `--embed-paths=absolute`.
* `#title`, `#version` y las listas `#texture` / `#sound` **sí** se almacenan en los objetos, y el enlace las usa (sección 4).
* Todos los archivos deberían ver las mismas cabeceras; la numeración de `#texture` / `#sound` es por unidad de traducción
  con `-c`.

### Archivos de dependencias

`-MD` escribe una regla de Make junto a la salida (`main.v32o` da `main.d`), con la lista de la fuente y de cada cabecera
leída, y `-MMD` omite las cabeceras del propio compilador (las de serie), que es lo que normalmente se quiere:

```bash
v32cc -c -MMD src/player.c -o obj/player.v32o
cat obj/player.d
# obj/player.v32o: src/player.c src/game.h src/player.h
```

`-MF file` da nombre al archivo de dependencias (necesario al leer la entrada estándar) y `-MT target` al objetivo que
contiene. En el enlace, `-MD` escribe `prog.d` para `prog.asm`, nombrando también los objetos y archivos dados en el enlace.

### Un pequeño Makefile

Esto construye el proyecto de `src/` (`main.c`, `player.c`, cabeceras, una textura y un sonido) mediante objetos separados.
Se ejecutó con `png2vircon` y `wav2vircon` sustituidos por stubs; con las herramientas reales el último paso crea el
cartucho.

```make
V32CC = v32cc
V32AS = v32as
NAME  = game

MAIN  = src/main.c
OTHER = $(filter-out $(MAIN),$(wildcard src/*.c))
OBJ   = $(OTHER:src/%.c=obj/%.v32o)

all: $(NAME).v32

$(NAME).v32: $(NAME).xml $(NAME).vbin ship.vtex beep.vsnd
	packrom $(NAME).xml -o $@

# main.c (with #title, #version and the #texture / #sound lines) is compiled in the link command here;
# it could as well be an object: all of these travel in .v32o files to the link's ROM definition.
$(NAME).asm: $(MAIN) $(OBJ)
	$(V32CC) -MMD $(MAIN) $(OBJ) -o $@ --rom-xml $(NAME).xml --no-build-scripts

$(NAME).xml: $(NAME).asm ;

$(NAME).vbin: $(NAME).asm
	$(V32AS) $<

obj/%.v32o: src/%.c
	@mkdir -p obj
	$(V32CC) -c -MMD $< -o $@

ship.vtex: src/gfx/ship.png
	png2vircon $< -o $@
beep.vsnd: src/sfx/beep.wav
	wav2vircon $< -o $@

clean:
	rm -rf obj $(NAME).asm $(NAME).xml $(NAME).vbin $(NAME).v32 $(NAME).d *.vtex *.vsnd

-include $(OBJ:.v32o=.d) $(NAME).d
.PHONY: all clean
```

`make` imprime entonces:

```
v32cc -c -MMD src/player.c -o obj/player.v32o
v32cc -MMD src/main.c obj/player.v32o -o game.asm --rom-xml game.xml --no-build-scripts
v32as game.asm
png2vircon src/gfx/ship.png -o ship.vtex
wav2vircon src/sfx/beep.wav -o beep.vsnd
packrom game.xml -o game.v32
```

Tocar `src/game.h` reconstruye ambos archivos; tocar `src/player.c` reconstruye `player.v32o` y vuelve a enlazar.

Si prefiere no escribir el Makefile, `--build-scripts=make` escribe uno por usted (sección 4).

---

## 4. Describir el cartucho en el código fuente

Las herramientas de serie quieren un XML escrito a mano para cada cartucho. `v32cc` lee seis directivas (todas menos `#tilemap` son de
v32c++; ninguna es del compilador de serie) y escribe él mismo el XML y los scripts que construyen el cartucho:

| Directiva | Significado |
|---|---|
| `#title "text"` | Título del cartucho; se conservan como máximo 63 caracteres. Gana la última vista. Por defecto: el nombre del archivo de salida sin extensión. |
| `#version text` | Versión del cartucho, escrita tal cual, como `mayor.menor` (`1.2`, `3.0`): `packrom` rechaza una versión sin punto, así que v32cc avisa (`-Wrom-hint`) de una como `3`. Por defecto `1.0`. |
| `#texture NAME "path/image.png"` | Añade una textura. `NAME` se convierte en una macro con su índice (0, 1, 2, ... por orden de aparición; el mismo archivo otra vez conserva su índice). |
| `#sound NAME "path/sound.wav"` | Lo mismo para un sonido. |
| `#tone NAME "path/music.tone"` | V32SYNTH: lee el archivo `.tone`, añade un `#sound` por cada forma de onda que usa, coloca el banco en la ROM y define `NAME_song`, `NAME_instrument`, ... para `synth_play` y el resto de `<v32synth.h>` ([SYNTH.md](SYNTH.md)). |
| `#tilemap NAME "level.tmx" ["Layer"]`, `"ground.vmap" WIDTH [HEIGHT]` | Una capa de un mapa de Tiled (o un `.vmap` ya convertido) como `static const int NAME[alto][ancho]` en la ROM, con `NAME_WIDTH` ... (abajo). |

Póngalas en una cabecera que incluyan todas las unidades. `src/game.h`:

```c
// game.h -- cartridge hints, in one header every unit includes
#title   "Space Shooter"
#version 1.2
#texture TEX_SHIP "gfx/ship.png"
#sound   SND_BEEP "sfx/beep.wav"
```

y `src/game.c`:

```c
#include "video.h"
#include "time.h"
#include "audio.h"
#include "game.h"

int main( void )
{
    select_texture( TEX_SHIP );
    define_region_topleft( 0, 0, 15, 15 );
    select_region( 0 );
    select_sound( SND_BEEP );
    while( 1 )
    {
        clear_screen( color_black );
        draw_region_at( 312, 172 );
        end_frame();
    }
}
```

Las rutas de las directivas se buscan relativas al archivo que las incluye, y luego en los directorios de `-I`. Un `.png` o `.wav` que no se encuentra es un aviso (`-Wrom-hint`) que nombra la ruta tal como se escribió y las
carpetas donde se buscó; los scripts esperan entonces el archivo donde lo tendría la carpeta del archivo que incluye.
Con `-c` (y a través de `-E`) el objeto lleva también ese lugar, como ruta absoluta (el archivo donde se encontró, o donde lo tendría la carpeta del archivo que incluye),
de modo que un enlace posterior lanzado desde otra carpeta convierte el mismo archivo que una compilación de programa completo.

### Mapas de baldosas: `#tilemap`

```c
#tilemap LEVEL "maps/level.tmx"            // la primera capa de baldosas del mapa
#tilemap WALLS "maps/level.tmx" "walls"    // la capa llamada "walls"
```

La línea se comporta como si allí se hubiera escrito esto (para un mapa de 40 x 30 con baldosas de 16 x 16):

```c
#define LEVEL_WIDTH 40
#define LEVEL_HEIGHT 30
#define LEVEL_TILE_WIDTH 16
#define LEVEL_TILE_HEIGHT 16
static const int LEVEL[30][40] = { ... };
```

así que `LEVEL[y][x]` es la baldosa de la columna `x`, fila `y` (primero la fila de arriba). Los números son los de `tiled2vircon`
de serie: el identificador de la baldosa menos el primero del mapa, de modo que un hueco vacío y la baldosa 0 valen 0. Las baldosas
volteadas o giradas pierden sus marcas (un aviso `-Wrom-hint`). El array está en la ROM, también con `--stock-mode`, y no necesita
paso de conversión ni entrada en la definición de ROM. Al ser `static`, puede estar en una cabecera que incluyan varias unidades: cada
unidad que lo lee tiene su copia en el cartucho, y la que no, no guarda nada (pero `--stock-mode` y `--keep-data` conservan los datos
sin usar).

El archivo se busca como el de las demás directivas (abajo); se acepta una ruta completa, y `-MD` lo incluye. Los datos de la capa
pueden ser CSV, Base64 (sin comprimir, zlib o gzip) o XML. Un archivo o capa que faltan, un mapa dañado o infinito, y un segundo
`#tilemap` con el mismo nombre y otro archivo o capa son errores; la misma línea repetida (una cabecera leída dos veces) se ignora.
`-E` escribe el array, así que su salida ya no necesita el `.tmx`.

**Mapas ya convertidos (`.vmap`).** El `tiled2vircon` de serie y `MEDIAtoVIRCON map.tmx` escriben un `.vmap` por capa: solo los
números de baldosa, una palabra de 32 bits cada uno, fila por fila.

```c
#tilemap GROUND "ground.vmap" 40 30        // 40 x 30 baldosas
#tilemap SKY "sky.vmap" 40                 // 40 de ancho; el alto se calcula
```

El archivo no dice lo ancho que es el mapa, así que `WIDTH` hace falta, en baldosas; `HEIGHT`, si se da, se comprueba. Los dos son
números enteros escritos tal cual, no macros. Dé los dos: un ancho equivocado que divida el número de baldosas da un mapa torcido sin
que se note. Hay `GROUND_WIDTH` y `GROUND_HEIGHT`, pero no el tamaño de baldosa. Un número menor que 0 se queda como está. Falta de
ancho, un tamaño que las baldosas no llenan y un archivo que no es un `.vmap` (vacío, o sin 4 bytes por baldosa) son errores.
`tiled2vircon` escribe 0 por una baldosa volteada en horizontal; las versiones hasta la v26.11.05 además escriben un archivo dañado
a partir de un mapa cuyo formato de capa de baldosas es Base64 (use CSV, o `MEDIAtoVIRCON`). Si tiene el `.tmx`, es más sencillo
nombrar ese.

### La definición de ROM: `--rom-xml`

```bash
cd src
v32cc game.c -o ../game.asm --rom-xml ../game.xml -v
```
```
compiling game.c
wrote build scripts (sh,bat) to /.../src
```

escribe `../game.asm`, `../game.xml`, `../gameOpt.xml`, y `Make.sh` / `Make.bat` en `src/`. (`gameOpt.xml`, la definición del gemelo optimizado, se escribe siempre que se da
`--rom-xml`, también con `--no-build-scripts`: lo que ejecuta un script o un Makefile produce todos los archivos que necesita después.) `game.xml`:

```xml
<?xml version="1.0" encoding="UTF-8" standalone="no" ?>
<rom-definition version="1.0">
    <rom type="cartridge" title="Space Shooter" version="1.2" />
    <binary path="game.vbin" />
    <textures>
        <texture path="ship.vtex" />
    </textures>
    <sounds>
        <sound path="beep.vsnd" />
    </sounds>
</rom-definition>
```

Como `packrom` lee cada ruta relativa al archivo XML, `v32cc` nombra el binario por su ruta desde la carpeta del XML (`<binary path="../build/g.vbin" />` para
`-o build/g.asm --rom-xml obj/g.xml`) y coloca los archivos convertidos (`.vtex`, `.vsnd`) junto a la
definición, con su nombre base (un nombre que choca recibe `_2`, `_3`, ...). `gameOpt.xml` es el mismo cartucho para la
compilación optimizada (sección 6): binario `gameOpt.vbin`, título `Space Shooter [optimized]`. `-b` produce
`type="bios"`.

**`--rom-xml-ext`** nombra los recursos convertidos con la propia ruta de la fuente cambiando solo la extensión
(`gfx/ship.png` pasa a ser `gfx/ship.vtex`), de modo que una regla de patrón de Makefile `%.vtex: %.png` puede hacer la
conversión en el sitio. Entonces ponga el XML junto a las fuentes, porque las rutas son relativas a él:

```
$ v32cc src/game.c -o game2.asm --rom-xml game2.xml --rom-xml-ext --no-build-scripts
    <texture path="gfx/ship.vtex" />
    <sound path="sfx/beep.vsnd" />
```

**Con compilación separada** las pistas `#title`, `#version`, `#texture` y `#sound` viajan todas en los objetos: un enlace de archivos `.v32o`
escribe el título y la versión que llevan los objetos (gana el último; dos distintos dan un aviso `-Wrom-hint`). Solo un enlace que no ve ninguna pista
escribe `title="game" version="1.0"` (nombre de la salida; versión por defecto). El Makefile de la sección 3 compila `main.c` en la orden de enlace,
lo que también funciona.

### Scripts de compilación: `--build-scripts`

Siempre que se da `--rom-xml`, `v32cc` escribe también `Make.sh` y `Make.bat` (el valor por defecto
`--build-scripts=sh,bat`), junto a la primera fuente, o en su carpeta padre cuando la fuente está en una carpeta `src/` y la
salida en una hermana como `obj/`. Entran primero en su propia carpeta. `--build-scripts=sh,bat,make` añade un `Makefile`;
`--build-scripts` a secas también funciona sin `--rom-xml` (la definición es entonces `output.xml`). `--no-build-scripts`
nunca los escribe (úselo cuando su propio Makefile es la compilación), `--build-script-dir=DIR` los coloca en otro directorio (se crea si hace falta), y `--assembler=CMD` (o la variable de entorno `V32CC_ASSEMBLER`) nombra el ensamblador que usan; el valor por
defecto es `v32as`. El ensamblador de serie (`assemble`) no lee la sintaxis mejorada que v32cc escribe por defecto, así que nombrarlo sin `--standard` es un
aviso (`-Wbuild-script`): añada `--standard`.

`src/Make.sh` del ejemplo (abreviado):

```bash
V32CC="${V32CC:-v32cc}"; need_tool "$V32CC"; need_tool v32as      # PACKROM, PNG2VIRCON, ... in the same way
"$V32CC" game.c -o ../game.asm --rom-xml ../game.xml --no-build-scripts || abort_build
if [ "$HAVE_OPT" = 1 ]; then "$V32OPT" $V32OPT_FLAGS ../game.asm -o ../gameOpt.asm || ...; fi   # v32opt -O3 by default
v32as -c ../game.asm -o ../game.vbin || abort_build
"$TEXCONV" gfx/ship.png -o ../ship.vtex || abort_build            # png2vircon, or MEDIAtoVIRCON
"$SNDCONV" sfx/beep.wav -o ../beep.vsnd || abort_build            # wav2vircon, or MEDIAtoVIRCON
"$PACKROM" ../game.xml -o bin/game.v32 || abort_build             # and bin/gameOpt.v32 with v32opt
```

Un script que ya existe y no lleva la línea «Generated by v32cc» nunca se sobrescribe (tipo de aviso `build-script`); uno
cuyo texto no cambiaría se deja como está. El script vuelve a ejecutar el compilador con `--no-build-scripts`, de modo que
no se reescribe a sí mismo. El `Makefile` generado ejecuta el compilador una sola vez para el ensamblador y los dos XML (los XML dependen del
ensamblador y no tienen receta propia), y sus reglas de empaquetado crean `bin/`.

#### Makefile, otros formatos multimedia y mensajes

Lo siguiente funciona igual en los scripts de construcción de v32as, v32cc, v32c++ y v32lua.

* **Qué scripts.** `--build-scripts=sh,bat,make` admite cualquiera de los tres. `--rom-xml` escribe `sh,bat` por defecto. `--build-script-dir=DIR` (o `--build-script-dir DIR`) los pone en otro sitio. `--title-opt=TEXT` y `--no-diff-opt-title` fijan el título del cartucho optimizado. Los scripts entran primero en su propia carpeta, así que se pueden ejecutar desde cualquier sitio.
* **El Makefile** (GNU make) tiene los pasos de `Make.sh`: `make` construye, `make clean` borra lo construido. Reconstruye lo que cambió, siguiendo los fuentes y las cabeceras. Un `Makefile` sin la marca `Generated by v32cc` nunca se reemplaza.
* **Variables**, en el entorno de `Make.sh` / `Make.bat` o en la línea de `make`: `V32CC`, `PACKROM`, `PNG2VIRCON`, `WAV2VIRCON`, `MEDIACONV` y `V32OPT` nombran programas; `V32OPT_FLAGS` sustituye a `-O3`; `NO_OPT=1` omite la construcción optimizada.
* **Texturas y sonidos.** Los `.png` y `.wav` los convierten `png2vircon` y `wav2vircon` de las DevTools; [MEDIAtoVIRCON](https://github.com/wedge1020/MEDIAtoVIRCON) los sustituye cuando no se encuentra el conversor oficial, o siempre con `FORCE_MEDIACONV=1`. Otros formatos (`.jpg`, `.gif`, `.bmp`, `.tga`, `.webp`, ... para texturas; `.mp3`, `.ogg`, `.flac`, `.opus`, ... para sonidos) los convierte `MEDIAtoVIRCON`, que solo necesita un proyecto que declare uno de esos ficheros. En una construcción de BIOS los sonidos que convierte reciben `--bios` (el límite de sonido de la BIOS). Un `.vtex` o `.vsnd` no necesita conversión.
* **Nombres iguales.** Dos ficheros que darían el mismo fichero convertido (`a.png` y `a.jpg` en una carpeta) se escriben como `a.vtex` y `a_2.vtex`.
* **Un paso optimizado que falla** es una advertencia, y el cartucho normal se construye igualmente (`make` también sigue). Se borra el `bin/NOMBREOpt.v32` anterior.

Los mensajes:

```
note: v32opt not used -- skipping the optimized (Opt) build
warning: v32opt failed -- skipping the optimized (Opt) build
warning: the optimized code did not assemble -- skipping the optimized (Opt) build
warning: the optimized cartridge was not packed
ERROR: NAME is needed to build, but was not found in PATH
ERROR: NAME is needed to convert media other than PNG and WAV, but was not found in PATH
```

```
v32cc ... --build-scripts=sh,bat,make ...
make
make NO_OPT=1
MEDIACONV=/opt/v32/MEDIAtoVIRCON ./Make.sh
```

---

## 5. La biblioteca de C

Los programas para la consola usan las cabeceras de serie, que son pequeñas y orientadas a palabras. Si quiere ISO C
(`printf`, `malloc`, `strtod`, `qsort`, `setjmp`, ...):

```bash
v32cc --hosted hello.c -o hello.asm
```

`--hosted` busca las cabeceras de la biblioteca antes que las de serie (donde ambas tienen un `string.h`, `math.h` o
`time.h`, gana la de la biblioteca; `video.h`, `input.h` y las demás cabeceras de la consola siguen disponibles, y el
`time.h` de la biblioteca sigue declarando `end_frame()`), fija `NULL` a 0 (salvo que dé `--null`), enlaza `libc.v32a`
(`libc-std.v32a` con `--standard`) y hace que volver de `main` llame a `exit`. Désela de nuevo en el enlace de objetos
compilados por separado. La eliminación de código muerto sigue aplicándose, así que solo paga por lo que usa.

La consola no tiene terminal ni sistema de archivos, así que la salida pasa por un gancho. Un programa que solo quiere
imprimir conecta primero el terminal de texto de 80x24 de la biblioteca:

```c
#include <stdio.h>
#include <v32term.h>

int main( void )
{
    v32_stdio_terminal();               /* stdout/stderr/stdin go to the 80x24 text screen */
    printf( "Hello, %s! 6 * 7 = %d, pi = %.3f\n", "v32cc", 6 * 7, 3.14159 );
    return 0;
}
```

```bash
v32cc --hosted hello.c -o hello.asm --rom-xml hello.xml --no-build-scripts
v32as hello.asm && packrom hello.xml -o hello.v32
```

Al ejecutarlo, la pantalla muestra `Hello, v32cc! 6 * 7 = 42, pi = 3.142` y, debajo, `[Press START]` (cuando `main` vuelve
con el terminal en uso, el aviso de salida espera a START y reinicia el cartucho; fije `v32_exit_prompt = NULL` para
omitirlo). Con `--standard` y `assemble` el programa es idéntico (43 704 bytes en ambos). Tamaño: este es grande porque
vienen con él la conversión exacta de flotantes de `printf` y la fuente del terminal; el hello de serie de la sección 2
ocupa 728 bytes.

Qué hay (véanse [inc/hosted/README.md](../inc/hosted/README.md) y [CONFORMANCE.md](CONFORMANCE.md)):

| Área | Notas |
|---|---|
| `string.h ctype.h stdlib.h stdio.h math.h time.h setjmp.h errno.h assert.h inttypes.h locale.h signal.h` | archivos en memoria para `fopen`; `stdout`/`stdin` mediante ganchos; `printf`/`scanf` con flotantes; `malloc` sobre una región de RAM; `qsort`, `strtod`; matemáticas a partir de las instrucciones de la consola |
| `<v32term.h>` | el terminal, el mando y un teclado en pantalla ([`man v32term`](../man/man3/v32term.3)) |
| `<curses.h>` | curses clásico sobre el terminal, o sobre un tty bajo v32nix ([`man v32-curses`](../man/man3/v32-curses.3)) |
| `<v32card.h>` | archivos en la tarjeta de memoria tras `fopen` ([`man v32card`](../man/man3/v32card.3)) |
| capa POSIX | `unistd.h`, `fcntl.h`, `pthread.h`, ... para programas bajo un sistema operativo; las llamadas al sistema pasan por la puerta del núcleo cuando lo hay ([POSIX.md](POSIX.md)) |
| `<v32arena.h>` | un asignador de arenas experimental ([ARENA.md](ARENA.md)) |
| `<v32tlsf.h>` | un montón experimental de tiempo constante; `--malloc=tlsf` pone `malloc`/`free` sobre él, con `--hosted` o sin él ([TLSF.md](TLSF.md)) |
| `--long-long=64` | `long long` de 64 bits, `int64_t`, `%lld`, `strtoll` (experimental, [LONGLONG.md](LONGLONG.md)) |
| no está | `complex.h`, `tgmath.h`, `threads.h`, E/S de caracteres anchos, `double` de 64 bits |

Para un programa que se ejecuta bajo el núcleo **v32nix**, use la otra variante de la biblioteca: `--hosted-libc=v32nix` (la
misma biblioteca sin el terminal, con curses escribiendo secuencias de escape en un tty). Es `--hosted` más
`libc-v32nix.v32a`; no hay conmutador en tiempo de ejecución.

`--freestanding` omite las cabeceras de serie, y `--nostdinc` todas las propias del compilador; con ellas usted aporta sus
propias cabeceras con `-I`.

Las páginas de manual de la propia biblioteca: [`v32cc-libc(3)`](../man/man3/v32cc-libc.3) es el punto de entrada, con
`v32-stdio`, `v32-main`, `v32-heap`, `v32-yield`, `v32-arena`, `v32term`, `v32-curses`, `v32card`; y una página
`vircon32-*(3)` por cada cabecera de serie (`vircon32-video`, `vircon32-audio`, ...). En el árbol, lea una con
`man -l man/man3/v32cc-libc.3`.

---

## 6. Depurar y optimizar

### Depuración: `-g`

```bash
v32cc -g hello.c -o hello.asm --rom-xml hello.xml --no-build-scripts
v32as -g hello.asm
```

`-g` hace que `v32cc` escriba marcadores en comentarios dentro del ensamblador (`;@src FILE:LINE` antes de cada sentencia,
`;@var` para parámetros, locales y globales, `;@scope` para bloques) y, junto a la salida:

| Archivo | Qué contiene |
|---|---|
| `hello.asm.debug` | `asmfile,asmline,cfile,cline[,function]`, una línea por sentencia: `hello.asm,173,hello.c,5,main` |
| `hello.asm.sym` | los símbolos (funciones `F`, variables `V`, datos de solo lectura `R`) en el formato de `--print-kept` |

Después `v32as -g` lee directamente los marcadores y escribe los archivos que usa el depurador, junto a `hello.vbin`:
`hello.vbin.debug` (dirección, archivo, línea, función), `hello.vbin.vars` (las locales como rangos de direcciones, p. ej.
`var,0x20000005,0x2000000B,texture_id,BP+2,int,...`) y `hello.vbin.sym`. Las instrucciones son exactamente las de una
compilación sin `-g`. La manera más antigua, `v32as -g --map hello.asm.debug hello.asm`, usa en cambio el archivo auxiliar
`.debug`.

Con compilación separada dé `-g` a la compilación y al enlace (un enlace sin él elimina los marcadores). No con `-o -`. El
formato de los marcadores está en [DEBUG.md](DEBUG.md).

En **v32sim**, ponga juntos el cartucho y sus archivos `.vbin.debug` / `.vbin.vars` / `.vbin.sym`; se encuentran junto al
cartucho, y con el modo de fuente activado (`-L C`, o `set mode = C`) `step` y `next` avanzan por línea de C, `break
FILE:LINE` y `list` funcionan, y `locals` muestra las variables del marco seleccionado. Véase el propio README de v32sim
(«Source-Level Debugging»); no ejecuté v32sim para esta página.

Tenga en cuenta que las funciones de las cabeceras de serie se compilan con su programa, así que un `step` dentro de
`clear_screen` muestra líneas de `video.h`; una sentencia que procede de una macro se asocia a la línea del uso de la macro.

### Optimizar: `-O1` y `--emit-hints`

**`v32cc` no optimiza.** `-O0`, `-O1`, `-O2`, `-O3` generan exactamente el mismo código. El optimizador es un programa
aparte, `v32opt`, que lee el ensamblador; `v32cc` le ayuda escribiendo lo que sabe de su propia salida como comentarios que
empiezan por `;@`:

```c
static inline int sq( int x ) { return x * x; }

int sum_squares( int* v, int n )
{
    int total = 0;
    #pragma unroll 4
    for( int i = 0; i < n; i++ )
        total += sq( v[i] );
    return total;
}

int main( void )
{
    int data[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
    return sum_squares( data, 8 );
}
```

```bash
v32cc -O1 h.c -o h.asm            # same as --emit-hints; --no-emit-hints overrides -O
grep '^;@' h.asm
```

```
;@hints 1 abi=caller-save
;@fn __function_sq_s0 inline leaf escapes=none
;@fn __function_sum_squares escapes=none
;@loop unroll=4
;@fn __function_main escapes=-8..-1
```

Los comentarios dicen qué funciones son hojas, de qué palabras del marco se toma la dirección (`escapes=`), qué accesos son
volátiles (`;@v`) y qué le ha pedido al optimizador en el código fuente. No cambian el programa. `v32opt` en sí es una
herramienta aparte: el `Make.sh` generado llama a `v32opt -O3 game.asm -o gameOpt.asm` y construye un segundo cartucho
optimizado cuando `v32opt` está en el `PATH` (`NO_OPT=1 ./Make.sh` lo omite; `make NO_OPT=1` con el Makefile generado).
`V32OPT=PATH` usa otro v32opt y `V32OPT_FLAGS="-O2"` otras opciones (la predeterminada es `-O3`), en el entorno de `Make.sh`
y `Make.bat` o en la línea de órdenes de `make`, igual que en los scripts que escribe v32as. Si falla un paso optimizado,
`Make.sh` y `Make.bat` imprimen un aviso y construyen de todos modos el cartucho normal
(`warning: v32opt failed -- skipping the optimized (Opt) build`), y lo mismo hace el Makefile. Los scripts borran antes un
`bin/NAMEOpt.v32` anterior, de modo que un gemelo en `bin/` siempre es de esta compilación; el Makefile lo borra cuando no
construye ningún gemelo (`make NO_OPT=1`, sin v32opt).

Lo que puede pedir en el código fuente:

| En el código fuente | Efecto en las indicaciones |
|---|---|
| `inline` (palabra clave), `__attribute__((always_inline))` | la función es candidata a expansión en línea (`always_inline` sea cual sea su longitud, hasta un límite) |
| `__attribute__((noinline))` | nunca se expande en línea |
| `__attribute__((hot))` / `((cold))` | como `inline` para el expansor y bucles calientes / no se expande en línea, los bucles no se desenrollan |
| `#pragma unroll N`, `#pragma GCC unroll N`, `#pragma unroll`, `#pragma nounroll` | en el siguiente `for` / `while` / `do`: `;@loop unroll=N`, `unroll=full`, `nounroll` |
| `#pragma v32cc loop hot unroll 8` | ambas palabras en un solo pragma |

Con compilación separada dé la opción a ambos pasos (`v32cc -c -O1 a.c`, luego `v32cc -O1 a.v32o -o prog.asm`): las líneas
de función las escribe la compilación, la cabecera el enlace. Todo está en [HINTS.md](HINTS.md).

---

## 7. Portar desde el compilador de serie

### Como sustituto directo de `compile`

Con v32cc instalado no necesita el compilador de serie: todo lo que compila el `compile` de serie lo compila también v32cc,
y el programa se comporta igual, una vez que v32cc funciona en su **modo sustituto**. Se consigue de cualquiera de estas
dos maneras:

* instale, enlace o copie v32cc con el nombre `compile` (`compile.exe` en Windows), delante del de serie en el `PATH` o en
  su lugar, y deje los scripts de compilación (`Make.sh`, `Make.bat`, un Makefile, un IDE) como están; o
* añada `--stock-mode` a una línea de órdenes de `v32cc`.

```bash
ln -s "$(command -v v32cc)" ~/bin/compile      # Linux / macOS: a link is enough, v32cc still finds its own headers
compile game.c -o game.asm                      # exactly as before
assemble game.asm -o game.vbin

v32cc --stock-mode game.c -o game.asm           # the same, by option
```

El modo es la línea de órdenes, la salida y el dialecto del compilador de serie, en todo lo que difieren de C o de los
valores por defecto propios de v32cc (v32cc(1), COMPATIBILIDAD CON EL COMPILADOR DE SERIE, tiene la lista completa):

| | el compilador de serie, y v32cc como `compile` | v32cc con su propio nombre |
|---|---|---|
| `Texture* a, b;` | dos punteros | `a` un puntero, `b` una `Texture` (C) |
| `struct P {...}; P p;` (una etiqueta usada como nombre de tipo) | se acepta (las cabeceras de serie lo hacen: `date_info`, `malloc_block`) | también se acepta, y en silencio en las cabeceras del propio compilador; `-Wall` (tipo `tag-as-type`) avisa en tus archivos: escribe `struct P` |
| `a == b` en estructuras | las compara palabra a palabra | un error (C) |
| `(B += 17) = x` | asigna `B` | un error (C) |
| `int c = f(1);` a nivel de archivo | se ejecuta al arrancar, antes de `main` | un error: no es constante (C) |
| `const int N = 100; int x = N;` a nivel de archivo | se ejecuta al arrancar (un objeto `const`, también uno `const` inicializado así; no como tamaño de matriz) | un error: un objeto `const` no es una expresión constante (C) |
| `-8 >> 1`, `x >> n` sobre un `int` | lógico: 2147483644 | aritmético: -4 (C, como gcc) |
| `010`, `'\0'` | diez, `'0'` (con un aviso) | ocho, 0 |
| constantes de coma flotante | redondeadas a seis decimales, como las escribe el compilador de serie | exactas |
| `(int*)0`, `sizeof "abc"` | dirección 0 (no `NULL`), 1 | `NULL`, 4 |
| globales `const`, globales sin usar, la primera dirección | en RAM, conservadas, 0 | en ROM, eliminadas, 1 |
| `-c`, la sintaxis del ensamblador | ignorado, `--standard` | solo compilar, la sintaxis de v32as |
| `#include "Defines.h"` escrito `"defines.h"`, o con `\` | se encuentra, como en Windows | se encuentra solo tal como está escrito (`\` funciona) |

Todo lo demás de v32cc sigue disponible en el modo (C estándar más allá del dialecto de serie, `?:`, `static`, `-Wall`,
`--asm-syntax=enhanced`, ...), de modo que un programa puede crecer más allá del dialecto de serie sin salir de él. Con su
propio nombre v32cc no cambia: los proyectos construidos sobre su C (v32c++, V32DOS, v32nix) no se ven afectados por el
modo.

`make realcheck` (abajo) comprueba todo esto contra el compilador de serie.

### Lo que se traslada sin cambios

* Las cabeceras de serie (`video.h`, `audio.h`, `input.h`, `time.h`, `math.h`, `string.h`, `memcard.h`, `misc.h`), entregadas sin modificar en `vircon32/` y en la ruta por defecto.
* La convención de llamada y el código de arranque de serie; los bloques `asm { "..." }` escritos a mano, con `{x}` para una variable y `{&x}` para la etiqueta de una global o función. Un bloque puede definir etiquetas, simples (`again:`, que entonces debe ser única en el programa) o locales a la función (`.again:`).
* Los archivos de datos `embedded`, y la sintaxis de declaradores de serie (`int[40] table;`).
* `NULL` es **-1**, y un puntero es verdadero cuando no es `NULL`, como en el compilador de serie. `--null 0` lo cambia.
* El comportamiento del programa: el `hello.c` de un programa de serie (con `void main`) compilado con `compile` + `assemble` y con `v32cc --standard` + `assemble` dibujó exactamente los mismos
  comandos de GPU a lo largo de 400 fotogramas. El ensamblador no es idéntico byte a byte (996 frente a 772 bytes): el compilador de serie conserva todas las globales, incluso una sin usar, y algunas funciones de cabecera que nadie llama; `v32cc` enlaza el programa completo y descarta ambas cosas.
* La línea de órdenes: `-o`, `-b`, `-v`, `-w`, `-g` significan lo que significan para `compile`. `-s`, `-S` y `--debugmode` se aceptan y se ignoran.

### Lo que puede morder

| De serie | v32cc | Qué hacer |
|---|---|---|
| `-c`, `-O1`..`-O3`, `-Wall` se aceptan y se ignoran | `-c` significa **solo compilar, escribir un `.v32o`** (sin `.asm`); `-O1` y superiores escriben indicaciones (comentarios); `-Wall` activa avisos | quite `-c` de los scripts escritos para `compile`, o ejecute v32cc como `compile` (arriba); lo demás es inofensivo |
| el `assemble` de serie | lee solo la salida de `--standard`; `v32as` lee ambas | pase `--standard` cuando conserve `assemble` (como `compile` es el valor por defecto) |
| `main` no debe devolver un valor (`error: in this compiler, function "main" cannot return any value`) | acepta `int main`, así que un programa que compila con `v32cc` puede no compilar con `compile` | conserve `void main` si todavía compila con ambos |
| se conserva toda global, la RAM empieza en 0 | las funciones muertas y las globales sin usar se eliminan; las globales empiezan en la dirección 1 de RAM (`--data-base`), de modo que la dirección 0 sigue siendo el puntero nulo | `--keep-data` conserva las globales; `--data-base 0` da la disposición de serie (ambos son el valor por defecto como `compile`) |
| un puntero guardado en un `int`, o al revés, sin conversión explícita es un error | se acepta; `-Wint-conversion` (desactivado por defecto) avisa | añada la conversión; `--warn-error=int-conversion` lo convierte en un error |
| `char`, `short` y `long` se leen como `int`: una palabra, sin desbordamiento cíclico | un `char` simple es una palabra completa que no se desborda cíclicamente, pero `short`, `unsigned short`, `signed char`, `unsigned char` e `int8_t`..`uint16_t` se desbordan a 16 / 8 bits (siguen siendo una palabra cada uno) | revise el código que guarda valores en `short`; véase abajo |
| las globales sin inicializar son cero, que no es `NULL` | igual | inicialice sus punteros (`int* p = NULL;`), como deben hacer los programas de serie |
| sin `#texture`, `#sound`, `#title`, `#version`; un XML escrito a mano | las directivas (sección 4) | opcional; los programas de serie las ignoran |
| el preprocesador de serie: `#include`, `#define`, `#undef`, condicionales, `#error`, `#warning` | todas ellas, más `#pragma`, `#embed`, `__has_include`, ... | nada que hacer |

Los programas de v32c++ / V32DOS usan la convención `NULL == 0`: `--target-compat=v32cxx` (o `--null 0`) la selecciona. Use
`--null 0` solo para código escrito para ello, y el mismo valor para todos los archivos de un programa: las propias
cabeceras de serie (el `malloc` de `misc.h`) están escritas para -1. `--hosted` implica 0 por usted.

### Comprobar v32cc contra el compilador de serie: `make realcheck`

`make realcheck` (en el árbol de fuentes) ejecuta los programas de prueba del propio compilador de serie,
`DevelopmentTools/CCompiler/Tests` del repositorio [ComputerSoftware](https://github.com/vircon32/ComputerSoftware), con
ambos compiladores. Usa una copia dada como `CS=`, o `../ComputerSoftware` / `../ComputerSoftware.git` junto al árbol de
v32cc, y si no la clona (`git clone --depth 1`) en `build/work/realcheck`. Construye a partir de ella el `compile` y el
`assemble` de serie con `g++` (sin necesitar SDL), compila cada prueba con el `compile` de serie y con v32cc ejecutado como
`compile`, ensambla ambos con el `assemble` de serie y, cuando se encuentra el `vrun` de v32sim (`VRUN=`, o mediante
`V32SIM_HOME`, `../v32sim`), ejecuta ambos y compara su RAM. El resultado de cada prueba se contrasta con
`tests/realcheck_expect.txt`, que da la razón de cada diferencia; sobre el repositorio de serie a fecha de 2026-11-25, 32 de
los 36 programas que compilan ambos compiladores se comportan igual, y los otros ocho se explican allí.

```bash
make realcheck                                   # finds or clones ComputerSoftware
make realcheck CS=~/src/ComputerSoftware          # a checkout of your own
make realcheck REALCHECK_FLAGS=--update           # record new outcomes (after checking them)
```

`tests/difftest.py` es la forma más antigua y de más bajo nivel: sus propios programas contra el compilador de serie.

```bash
python3 tests/difftest.py STOCKBIN VRUN V32CC WORKDIR tests/stock/*.c     # STOCKBIN: the folder with the stock compile and assemble
```

Contra el propio conjunto de pruebas del compilador de serie (`make realcheck`, sección 7): 32 de los 36 programas que
compilan ambos compiladores se comportan igual; `tests/realcheck_expect.txt` explica el resto.

---

## 8. Límites conocidos

* **Todo es una palabra de 32 bits.** `sizeof(char) == sizeof(short) == sizeof(int) == sizeof(long) == sizeof(long long) == sizeof(double) == 1`, y también todo puntero; `sizeof` cuenta palabras,
  una diferencia de punteros es una diferencia de palabras, `CHAR_BIT` es 32. Las cadenas son arrays de palabras (de ahí `int*` en las cabeceras de serie). Los bytes de un formato de archivo o de un paquete de red hay que empaquetarlos y desempaquetarlos a mano.
* **`long long` es de 32 bits** (tipo de aviso `long-long`) salvo que todos los archivos se compilen con `--long-long=64` ([LONGLONG.md](LONGLONG.md)); si no, `int64_t`, `uint64_t`, `intmax_t` son typedefs silenciosos de 32 bits. `double` y `long double` son el mismo flotante de 32 bits que `float`
  (`DBL_DIG` es 6).
* **Tipos estrechos:** un `char` simple nunca se desborda cíclicamente; `short`, `signed char`, `unsigned char` y los tipos de ancho fijo de 8/16 bits sí (`short s = 70000` da 4464) pero ocupan una palabra completa. `limits.h` les da
  sus límites de 8/16 bits (`UCHAR_MAX` 255, `SHRT_MAX` 32767, ...), mientras que `CHAR_BIT` sigue siendo 32 y `CHAR_MIN`/`CHAR_MAX` cubren el rango de un `int` ([CONFORMANCE.md](CONFORMANCE.md)).
* **Los anchos de los campos de bits no se hacen cumplir** (tipo de aviso `bitfield`). El código de arranque pone a cero las variables globales, como dice C, sea lo que sea lo que una BIOS dejó en la RAM (`--no-clear-globals` lo quita; con `--data-after-text` y `--pic-data` lo hace el cargador). La división por cero provoca una excepción en la CPU.
* **No se admiten:** arrays de longitud variable, `_Complex`, `_BitInt`, `goto` calculado, `asm` a nivel de archivo, `asm` extendido de GNU, `alloca`, `#include_next`, `<threads.h>`. `_Alignas` se analiza y se ignora. Los parámetros
  desconocidos de `#embed` y los builtins `__atomic_*` desconocidos son errores.
* **Dialecto:** `__STDC_VERSION__` es `199901L` y no hay opción `-std=`; `true`, `false` y `bool` están siempre definidos. v32cc no afirma conformidad con ninguna edición de ISO C
  ([CONFORMANCE.md](CONFORMANCE.md) dice exactamente dónde se desvía).
* **Objetos:** ligados a la versión del compilador; un objeto de sintaxis mejorada no puede enlazarse en un programa `--standard`; los archivos incrustados se leen al enlazar desde la
  ruta registrada.
* **La compilación por etapas** (`v32cpp`, `v32cc1`, `v32ld`, `v32cc-driver`; [STAGES.md](STAGES.md)) da los mismos objetos y ensamblador, pero el driver rechaza `--build-scripts`, pasa las opciones `-O...` a todas las etapas
  (de modo que la primera etapa rechaza `-Os`) y necesita un anfitrión POSIX. Estos programas se construyen con `make stages` y `make driver` y no forman parte de una instalación de versión publicada.
* **Los hilos** de la biblioteca solo se han comprobado contra un núcleo simulado; `strtok`, `localtime`, `rand` y `getenv` mantienen estado estático sin protección. La propia biblioteca se compila sin `--yield-points`.

Más en [`NOTES.md`](../NOTES.md) (estado y lista de tareas pendientes), [`CHANGES.md`](../CHANGES.md) (historial) y las notas de diseño: [DESIGN.md](DESIGN.md), [OBJECT-FORMAT.md](OBJECT-FORMAT.md), [TOOLS.md](TOOLS.md), [MEMORY.md](MEMORY.md).
