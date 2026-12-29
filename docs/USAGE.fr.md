[English](USAGE.md) | **Français**

# Utiliser v32cc : d'un fichier `.c` à une cartouche

Cette page parcourt les tâches de tous les jours : installer le compilateur, construire une première cartouche, répartir un
projet sur plusieurs fichiers, décrire la cartouche depuis la source, utiliser la bibliothèque C, déboguer et optimiser, et
faire passer un programme du `compile` officiel à v32cc. Elle suppose que vous connaissez le C et la chaîne d'outils officielle
(`compile` -> `assemble` -> `packrom`). Chaque commande présentée ici a été exécutée ; les sorties montrées sont réelles.

Les détails se trouvent ailleurs : la liste complète des options est `v32cc --help` et [`man v32cc`](../man/fr/man1/v32cc.1) ;
le dialecte et ses écarts par rapport à l'ISO C sont dans [CONFORMANCE.md](CONFORMANCE.md) ; la bibliothèque C est décrite par
[`man v32cc-libc`](../man/man3/v32cc-libc.3) et [`inc/hosted/README.md`](../inc/hosted/README.md).

*Les documents liés ici (CONFORMANCE.md, DEBUG.md, HINTS.md, etc.) et les pages de `man3` restent en anglais.*

---

## 1. Installation

### Depuis un zip de version publiée

Décompressez le zip dans le dossier des outils de Vircon32, de façon à obtenir :

```
v32tools/
    v32cc            (v32cc.exe on Windows)
    include/v32cc/   the headers: stock Vircon32 (vircon32/), freestanding, and the C library's (hosted/)
    library/v32cc/   libc.v32a  libc-std.v32a  libc-v32nix.v32a  libc-v32nix-std.v32a
    docs/v32cc/      this guide, the design notes, the man pages
```

Mettez `v32tools` dans votre `PATH` (ou appelez `v32cc` par son chemin) et vérifiez :

```bash
v32cc --version
```

La disposition du zip est celle du dossier `v32tools`, et chaque fichier qu'il ajoute porte le nom de v32cc
(`include/v32cc/`, `library/v32cc/`, `docs/v32cc/`) ; il se décompresse donc à côté de v32as, v32lua et des autres outils sans
toucher aux leurs. Des ensembles d'outils Vircon32 (la collection v32tools, ou les ExtendedDevTools de Vircon32) peuvent
l'installer avec eux ; il ne remplace pas le `compile` officiel, sauf si vous le liez sous ce nom (section 7).

Le compilateur n'a besoin ni de variable d'environnement ni d'option pour trouver ses en-têtes et sa bibliothèque : il
cherche à côté de son propre exécutable (après avoir suivi les liens symboliques). Déplacer tout le dossier ne pose aucun
problème.

### Comment le compilateur trouve ses fichiers

Relativement au répertoire `<dir>` qui contient l'exécutable, puis aux emplacements fixés à la compilation (`V32CC_INCDIR`,
`V32CC_LIBDIR` ; la construction par défaut utilise `/usr/local/Vircon32/v32tools/include/v32cc` et `.../library/v32cc`) :

| Recherché | dans, dans cet ordre |
|---|---|
| en-têtes | `<dir>/inc`, `<dir>/../inc`, répertoire d'en-têtes compilé en dur, `<dir>/../Vircon32/v32tools/include/v32cc`, `<dir>/include/v32cc` |
| idem, avec `--hosted` | chacun de ceux-ci suivi de `/hosted` |
| idem, sauf avec `--freestanding` | chacun de ceux-ci suivi de `/vircon32` (les en-têtes officiels) |
| archives de bibliothèque (`--hosted`) | `<dir>/lib`, `<dir>/../lib`, répertoire de bibliothèques compilé en dur, `<dir>/../Vircon32/v32tools/library/v32cc`, `<dir>/library/v32cc` |

Toutes ces dispositions fonctionnent donc, et ce sont celles que produit la construction :

| Disposition | Compilateur | En-têtes | Bibliothèque |
|---|---|---|---|
| dans l'arbre des sources (`make`) | `bin/v32cc` | `inc/` | `bin/lib/` |
| `make install` | `~/.local/lib/v32cc/bin/v32cc`, lié depuis `~/bin/v32cc` | `~/.local/lib/v32cc/inc/` | `~/.local/lib/v32cc/bin/lib/` |
| `make sysinstall`, `cmake --install` (Unix) | `/usr/local/bin/v32cc` | `/usr/local/Vircon32/v32tools/include/v32cc/` | `/usr/local/Vircon32/v32tools/library/v32cc/` |
| zip de version publiée, installation CMake sous Windows | `v32tools/v32cc[.exe]` | `v32tools/include/v32cc/` | `v32tools/library/v32cc/` |

`-I dir` ajoute au début du chemin des en-têtes ; `--nostdinc` le supprime entièrement.
Les en-têtes Vircon32 officiels (`video.h`, `input.h`, ...) sont dans le sous-dossier `vircon32/` et se trouvent par défaut
dans le chemin, de sorte que `#include "video.h"` fonctionne comme avec le compilateur officiel. `-MD`
(section 3) liste ce qui a réellement été lu ; `-v` n'affiche que `compiling fichier.c` pour chaque source.

### Depuis les sources

Il vous faut un compilateur C99 et `make`, rien d'autre (l'analyseur lexical et l'analyseur syntaxique sont écrits à la main ;
Python 3 ne sert que pour les tests).

```bash
make                 # bin/v32cc, and the C library: bin/lib/libc.v32a, libc-std.v32a, libc-v32nix.v32a, libc-v32nix-std.v32a
make check           # the cheap self-test (needs python3, no console)
make install         # into ~/.local/lib/v32cc, a link in ~/bin, man pages in ~/.local/share/man
make sysinstall      # system-wide, may need sudo: /usr/local/bin, /usr/local/Vircon32/v32tools/..., docs and man pages
```

`make sysinstall DEST_LANG=fr` (ou `es` ; `en` par défaut) installe les documents et les pages de manuel de la section 1 en français (ou
en espagnol) sous leurs noms habituels ; ce qui n'est pas traduit est installé en anglais.

`make sysinstall PREFIX=/opt` (ou `VROOT=`, `MANDIR=`, `DESTDIR=`) change les emplacements ; les répertoires d'en-têtes et de
bibliothèques sont compilés dans le binaire comme solution de repli, et le Makefile le reconstruit donc quand ils changent. Un
`make` complet prend quelques secondes.

Avec CMake (la même disposition ; sous Windows l'installation se fait dans `v32tools/` comme dans le zip) :

```bash
cmake -S . -B build-cmake            # MSYS2/MinGW: add -G "MSYS Makefiles"; not in ./build, which the Makefile owns
cmake --build build-cmake
cmake --install build-cmake          # --prefix DIR or -DCMAKE_INSTALL_PREFIX=DIR to choose where
```

Les pages de manuel sont installées dans les deux cas ; lisez-en une depuis l'arbre avec `man -l man/man1/v32cc.1` (ou
`man -l man/fr/man1/v32cc.1` pour la version française).

### Ce dont vous avez encore besoin

`v32cc` écrit de l'assembleur ; il vous faut donc un assembleur : **`v32as`** (par défaut ; il comprend tout ce qu'écrit
`v32cc`) ou l'`assemble` officiel (ajoutez alors `--standard`). Pour fabriquer une cartouche, il vous faut `packrom`, et pour
les images et les sons `png2vircon` et `wav2vircon`, tous issus des outils Vircon32 officiels. Facultatifs : `v32opt`
(optimiseur, section 6) et `v32sim` (débogueur, section 6).

---

## 2. Un premier programme

`hello.c`, avec les en-têtes officiels :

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

### Avec v32as

```bash
v32cc hello.c -o hello.asm --rom-xml hello.xml --no-build-scripts
v32as hello.asm                       # -> hello.vbin
packrom hello.xml -o hello.v32        # -> the cartridge
```

`--rom-xml` écrit la définition de ROM que lit `packrom`. Vous pourriez l'écrire à la main, mais `packrom` exige des éléments
`<textures>` et `<sounds>`, même vides, et `v32cc` les écrit :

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

Sans `--no-build-scripts`, `--rom-xml` écrit aussi `Make.sh` et `Make.bat` à côté de la source, ainsi qu'une seconde
définition, `helloOpt.xml` (section 4). Je les ai omis pour garder l'exemple court.

### Avec l'assembleur officiel

L'`assemble` officiel ne lit que la syntaxe officielle ; demandez-la donc :

```bash
v32cc --standard hello.c -o hello.asm --rom-xml hello.xml --no-build-scripts
assemble hello.asm                    # -> hello.vbin
packrom hello.xml -o hello.v32
```

La sortie par défaut (« enrichie ») et la sortie `--standard` s'assemblent en un programme identique : les deux `hello.vbin`
(728 octets) et les deux `hello.v32` (856 octets) se sont révélés égaux à la comparaison. `--asm-syntax=enhanced` et
`--asm-syntax=standard` en sont les formes longues.

### L'exécuter

Chargez `hello.v32` dans n'importe quel émulateur Vircon32. Pour vérifier depuis un script, l'exécuteur sans interface de
v32sim fonctionne sur les mêmes fichiers :

```bash
v32orun --bios StandardBios.v32 --cart hello.v32 -f 700 -g | grep 'pt=(100,100)' | head -1
# F250 GPU DrawRegion tex=-1 reg=72 pt=(100,100) ... SCREEN=(100.00,100.00 10.00x20.00)
```

(`reg=72` est `H` ; l'écran de démarrage du BIOS dure les 250 premières images.)

Autres options à connaître dès le premier jour : `-o` nomme la sortie (par défaut : la première entrée avec `.asm` ; `-o -`
désigne la sortie standard ; un dossier manquant dans le chemin est créé, donc `-o obj/game.asm` fonctionne dans une arborescence neuve, de même que `--rom-xml`, `-MF` et les autres fichiers de sortie) ; `-b` construit un BIOS au lieu d'une cartouche (vous devez définir `error_handler()`) ; `-E`
ne fait que prétraiter ; `-v` nomme chaque entrée au moment où elle est compilée ; `--stats` affiche les tailles et
l'utilisation de la mémoire ; `--help` liste tout.

### Avertissements

```bash
v32cc -Wall w.c -o w.asm
```
```
w.c:6:16: warning: 'x' is used uninitialized [-Wuninitialized]
w.c:3:9: warning: unused variable 'unused' [-Wunused-variable]
w.c:1:5: warning: control reaches the end of non-void function 'f' [-Wmissing-return]
w.c:8:25: warning: 'long long' is a 32-bit word on Vircon32 [-Wlong-long]
```

Chaque avertissement a une catégorie : `-Wkind` / `-Wno-kind` l'active ou la désactive, `--warn-error` (tous) ou
`--warn-error=kind,-kind` en transforment certains en erreurs, `-w` les fait tous taire, `--list-warnings` liste les
catégories et celles qui sont désactivées par défaut. `-Wall` et `-Wextra` sont équivalents et activent les quatre catégories
de contrôle ci-dessus et `tag-as-type` (une étiquette de struct utilisée comme nom de type, section 7).

---

## 3. Projets à plusieurs fichiers

### Objets, archives, édition de liens

`-c` compile chaque source en un objet (`.v32o`) sans faire l'édition de liens ; l'éditeur de liens est `v32cc` lui-même, qui
accepte sources, objets et archives (`.v32a`) en tout mélange, reconnus à leur contenu :

```bash
v32cc -c main.c                                  # -> main.v32o
v32cc -c util.c                                  # -> util.v32o
v32cc --archive -o libutil.v32a util.v32o        # pack objects into an archive
v32cc main.v32o libutil.v32a -o prog.asm         # link: -> prog.asm
v32as prog.asm
```

L'édition de liens ne garde que ce qui est atteignable depuis `main` (ou la fonction nommée par `-e`). `--archive` découpe
d'abord chaque objet en morceaux qui peuvent être liés seuls ; un programme qui appelle une seule fonction d'une bibliothèque
obtient donc cette fonction et ce dont elle a besoin. Les membres d'une archive ne sont repris que s'ils définissent quelque
chose dont on a besoin. Pour conserver quelque chose que personne n'appelle, utilisez `-k name` (ou `-k 'PREFIX*'`, entre
guillemets) ou `__attribute__((used))`, et voyez ce qui a survécu avec `--print-kept` :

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

`--keep-data` conserve toutes les variables globales ; `--allow-undefined` permet à l'édition de liens de se terminer avec un
appel vers une étiquette que l'étape d'assemblage doit fournir.

Règles à retenir :

* Les options qui affectent l'analyse et la génération de code (`-I -D -U --hosted --freestanding --null --standard --long-long= --malloc= -g --yield-points -O --emit-hints`)
  appartiennent à l'étape `-c` ; les options d'édition de liens (`-b -e -k --data-base --keep-data --allow-undefined`)
  appartiennent à l'édition de liens.
  `--hosted` est redonné à l'édition de liens, c'est là que la bibliothèque est ajoutée. `-g` et `--emit-hints` vont aux deux
  étapes.
* Un objet enregistre la syntaxe d'assembleur pour laquelle il a été compilé : un objet enrichi ne peut pas être lié dans un
  programme `--standard`. Les objets sont liés à la version du compilateur qui les a écrits ; reconstruisez après une mise à
  jour.
* Les fichiers nommés par `embedded` et `#embed` sont lus à l'édition de liens depuis le chemin enregistré lors de la
  compilation de l'objet : gardez le répertoire de travail, ou utilisez `--embed-paths=absolute`.
* `#title`, `#version` et les listes `#texture` / `#sound` **sont** stockés dans les objets, et l'édition de liens les utilise (section 4).
* Les mêmes en-têtes devraient être vus par chaque fichier ; avec `-c`, la numérotation de `#texture` / `#sound` est propre à
  chaque unité de traduction.

### Fichiers de dépendances

`-MD` écrit une règle Make à côté de la sortie (`main.v32o` donne `main.d`), listant la source et chaque en-tête lu, et `-MMD`
omet les en-têtes propres au compilateur (les officiels), ce qu'on souhaite le plus souvent :

```bash
v32cc -c -MMD src/player.c -o obj/player.v32o
cat obj/player.d
# obj/player.v32o: src/player.c src/game.h src/player.h
```

`-MF file` nomme le fichier de dépendances (nécessaire quand on lit l'entrée standard) et `-MT target` la cible qui s'y
trouve. À l'édition de liens, `-MD` écrit `prog.d` pour `prog.asm`, en nommant aussi les objets et archives donnés à
l'édition de liens.

### Un petit Makefile

Celui-ci construit le projet de `src/` (`main.c`, `player.c`, des en-têtes, une texture et un son) à travers des objets
séparés. Il a été exécuté avec `png2vircon` et `wav2vircon` remplacés par des bouchons ; avec les vrais outils, la dernière
étape produit la cartouche.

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

`make` affiche alors :

```
v32cc -c -MMD src/player.c -o obj/player.v32o
v32cc -MMD src/main.c obj/player.v32o -o game.asm --rom-xml game.xml --no-build-scripts
v32as game.asm
png2vircon src/gfx/ship.png -o ship.vtex
wav2vircon src/sfx/beep.wav -o beep.vsnd
packrom game.xml -o game.v32
```

Toucher `src/game.h` reconstruit les deux fichiers ; toucher `src/player.c` reconstruit `player.v32o` et refait
l'édition de liens.

Si vous préférez ne pas écrire le Makefile, `--build-scripts=make` en écrit un pour vous (section 4).

---

## 4. Décrire la cartouche dans la source

Les outils officiels demandent un XML écrit à la main pour chaque cartouche. `v32cc` lit six directives (toutes sauf `#tilemap` sont
celles de v32c++ ; aucune n'est du compilateur officiel) et écrit lui-même le XML, ainsi que les scripts qui construisent la cartouche :

| Directive | Signification |
|---|---|
| `#title "text"` | Titre de la cartouche ; 63 caractères au plus sont conservés. La dernière rencontrée l'emporte. Par défaut : le nom du fichier de sortie sans extension. |
| `#version text` | Version de la cartouche, écrite telle quelle, sous la forme `majeur.mineur` (`1.2`, `3.0`) : `packrom` refuse une version sans point, donc v32cc avertit (`-Wrom-hint`) pour une version comme `3`. Par défaut `1.0`. |
| `#texture NAME "path/image.png"` | Ajoute une texture. `NAME` devient une macro pour son indice (0, 1, 2, ... dans l'ordre d'apparition ; le même fichier une seconde fois garde son indice). |
| `#sound NAME "path/sound.wav"` | De même pour un son. |
| `#tone NAME "path/music.tone"` | V32SYNTH : lit le fichier `.tone`, ajoute un `#sound` par forme d'onde utilisée, place la banque en ROM et définit `NAME_song`, `NAME_instrument`, ... pour `synth_play` et le reste de `<v32synth.h>` ([SYNTH.md](SYNTH.md)). |
| `#tilemap NAME "level.tmx" ["Layer"]`, `"ground.vmap" WIDTH [HEIGHT]` | Une couche d'une carte Tiled (ou un `.vmap` déjà converti) comme `static const int NAME[hauteur][largeur]` en ROM, avec `NAME_WIDTH` ... (ci-dessous). |

Mettez-les dans un seul en-tête que chaque unité inclut. `src/game.h` :

```c
// game.h -- cartridge hints, in one header every unit includes
#title   "Space Shooter"
#version 1.2
#texture TEX_SHIP "gfx/ship.png"
#sound   SND_BEEP "sfx/beep.wav"
```

et `src/game.c` :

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

Les chemins des directives sont cherchés relativement au fichier qui inclut, puis dans les répertoires `-I`. Un `.png` ou `.wav` introuvable donne un avertissement (`-Wrom-hint`) qui nomme le chemin tel qu'il a été écrit et les dossiers
consultés ; les scripts attendent alors le fichier là où le dossier du fichier qui inclut le placerait.
Avec `-c` (et par `-E`) l'objet porte aussi cet emplacement, en chemin absolu (le fichier là où il a été trouvé, ou là où le dossier du fichier qui inclut le placerait),
de sorte qu'une édition de liens lancée plus tard depuis un autre dossier convertit le même fichier qu'une compilation du programme entier.

### Cartes de tuiles : `#tilemap`

```c
#tilemap LEVEL "maps/level.tmx"            // la première couche de tuiles de la carte
#tilemap WALLS "maps/level.tmx" "walls"    // la couche appelée « walls »
```

La ligne se comporte comme si l'on avait écrit ceci à cet endroit (pour une carte de 40 x 30 à tuiles de 16 x 16) :

```c
#define LEVEL_WIDTH 40
#define LEVEL_HEIGHT 30
#define LEVEL_TILE_WIDTH 16
#define LEVEL_TILE_HEIGHT 16
static const int LEVEL[30][40] = { ... };
```

`LEVEL[y][x]` est donc la tuile de la colonne `x`, ligne `y` (la ligne du haut d'abord). Les nombres sont ceux de l'outil officiel
`tiled2vircon` : l'identifiant de la tuile moins le premier de la carte, si bien qu'une case vide et la tuile 0 valent toutes deux 0.
Les tuiles retournées ou pivotées perdent leurs marques (un avertissement `-Wrom-hint`). Le tableau est en ROM, même avec
`--stock-mode`, et ne demande ni conversion ni entrée dans la définition de ROM. Étant `static`, il peut se trouver dans un en-tête
inclus par plusieurs unités : chaque unité qui le lit en a sa copie dans la cartouche, les autres ne stockent rien (mais
`--stock-mode` et `--keep-data` gardent les données inutilisées).

Le fichier est cherché comme celui des autres directives (ci-dessous) ; un chemin complet est accepté, et `-MD` le liste. Les données
d'une couche peuvent être en CSV, en Base64 (brut, zlib ou gzip) ou en XML. Un fichier ou une couche manquants, une carte abîmée ou
infinie, et un second `#tilemap` du même nom avec un autre fichier ou une autre couche sont des erreurs ; la même ligne répétée (un
en-tête lu deux fois) est ignorée. `-E` écrit le tableau, sa sortie n'a donc plus besoin du `.tmx`.

**Cartes déjà converties (`.vmap`).** L'outil officiel `tiled2vircon` et `MEDIAtoVIRCON map.tmx` écrivent un `.vmap` par couche :
seulement les numéros de tuile, un mot de 32 bits chacun, ligne par ligne.

```c
#tilemap GROUND "ground.vmap" 40 30        // 40 x 30 tuiles
#tilemap SKY "sky.vmap" 40                 // 40 de large ; la hauteur est calculée
```

Le fichier ne dit pas la largeur de la carte : `WIDTH` est donc nécessaire, en tuiles ; `HEIGHT`, si elle est donnée, est vérifiée.
Les deux sont des nombres entiers écrits tels quels, pas des macros. Donnez les deux : une largeur fausse qui divise le nombre de
tuiles donne une carte décalée sans que cela se voie. Il y a `GROUND_WIDTH` et `GROUND_HEIGHT`, mais pas la taille des tuiles. Un
nombre inférieur à 0 reste tel quel. Une largeur absente, une taille que les tuiles ne remplissent pas et un fichier qui n'est pas un
`.vmap` (vide, ou pas 4 octets par tuile) sont des erreurs. `tiled2vircon` écrit 0 pour une tuile retournée horizontalement ; les
versions jusqu'à la v26.11.05 écrivent aussi un fichier abîmé à partir d'une carte dont le format de calque de tuiles est Base64
(utilisez CSV, ou `MEDIAtoVIRCON`). Si vous avez le `.tmx`, il est plus simple de nommer celui-là.

### La définition de ROM : `--rom-xml`

```bash
cd src
v32cc game.c -o ../game.asm --rom-xml ../game.xml -v
```
```
compiling game.c
wrote build scripts (sh,bat) to /.../src
```

écrit `../game.asm`, `../game.xml`, `../gameOpt.xml`, ainsi que `Make.sh` / `Make.bat` dans `src/`. (`gameOpt.xml`, la définition du jumeau optimisé, est écrit dès que
`--rom-xml` est donné, même avec `--no-build-scripts` : ce qu'un script ou un Makefile lance produit tous les fichiers dont il a besoin ensuite.) `game.xml` :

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

Comme `packrom` lit chaque chemin relativement au fichier XML, `v32cc` nomme le binaire par son chemin depuis le dossier du XML (`<binary path="../build/g.vbin" />` pour
`-o build/g.asm --rom-xml obj/g.xml`) et place les fichiers convertis (`.vtex`, `.vsnd`) à côté de
la définition, sous leur nom de base (un nom qui entre en conflit reçoit `_2`, `_3`, ...). `gameOpt.xml` est la même
cartouche pour la construction optimisée (section 6) : binaire `gameOpt.vbin`, titre `Space Shooter [optimized]`. `-b` produit
`type="bios"`.

**`--rom-xml-ext`** nomme les ressources converties d'après le chemin propre de la source, avec seulement l'extension changée
(`gfx/ship.png` devient `gfx/ship.vtex`), de sorte qu'une règle de motif de Makefile `%.vtex: %.png` peut faire la conversion
sur place. Mettez alors le XML à côté des sources, car les chemins lui sont relatifs :

```
$ v32cc src/game.c -o game2.asm --rom-xml game2.xml --rom-xml-ext --no-build-scripts
    <texture path="gfx/ship.vtex" />
    <sound path="sfx/beep.vsnd" />
```

**Avec la compilation séparée**, les indications `#title`, `#version`, `#texture` et `#sound` voyagent toutes dans les objets : une édition de liens de
fichiers `.v32o` écrit le titre et la version que portent les objets (le dernier l'emporte ; deux différents donnent un avertissement `-Wrom-hint`). Seule une
édition de liens qui ne voit aucune indication écrit `title="game" version="1.0"` (nom de la sortie ; version par défaut). Le Makefile de la section 3
compile `main.c` dans la commande d'édition de liens, ce qui fonctionne aussi.

### Scripts de construction : `--build-scripts`

Chaque fois que `--rom-xml` est donné, `v32cc` écrit aussi `Make.sh` et `Make.bat` (le `--build-scripts=sh,bat` par défaut), à
côté de la première source, ou dans son parent quand la source est dans un dossier `src/` et la sortie dans un dossier frère
tel que `obj/`. Ils se placent d'abord dans leur propre dossier. `--build-scripts=sh,bat,make` ajoute un `Makefile` ;
`--build-scripts` seul fonctionne aussi sans `--rom-xml` (la définition est alors `output.xml`). `--no-build-scripts` ne les
écrit jamais (utilisez-le quand votre propre Makefile est la construction), `--build-script-dir=DIR` les place dans un autre répertoire (créé au besoin), et `--assembler=CMD` (ou la variable d'environnement `V32CC_ASSEMBLER`) nomme l'assembleur qu'ils
utilisent ; par défaut c'est `v32as`. L'assembleur officiel (`assemble`) ne lit pas la syntaxe enrichie que v32cc écrit par défaut : le nommer sans `--standard`
est un avertissement (`-Wbuild-script`), ajoutez `--standard`.

`src/Make.sh` de l'exemple (abrégé) :

```bash
V32CC="${V32CC:-v32cc}"; need_tool "$V32CC"; need_tool v32as      # PACKROM, PNG2VIRCON, ... in the same way
"$V32CC" game.c -o ../game.asm --rom-xml ../game.xml --no-build-scripts || abort_build
if [ "$HAVE_OPT" = 1 ]; then "$V32OPT" $V32OPT_FLAGS ../game.asm -o ../gameOpt.asm || ...; fi   # v32opt -O3 by default
v32as -c ../game.asm -o ../game.vbin || abort_build
"$TEXCONV" gfx/ship.png -o ../ship.vtex || abort_build            # png2vircon, or MEDIAtoVIRCON
"$SNDCONV" sfx/beep.wav -o ../beep.vsnd || abort_build            # wav2vircon, or MEDIAtoVIRCON
"$PACKROM" ../game.xml -o bin/game.v32 || abort_build             # and bin/gameOpt.v32 with v32opt
```

Un script qui existe déjà et ne porte pas la ligne « Generated by v32cc » n'est jamais écrasé (catégorie d'avertissement
`build-script`) ; un script dont le texte ne changerait pas est laissé tel quel. Le script relance le compilateur avec
`--no-build-scripts`, et ne se réécrit donc pas lui-même. Le `Makefile` généré lance le compilateur une seule fois pour l'assembleur et les deux XML (les XML dépendent de
l'assembleur et n'ont pas de recette propre), et ses règles d'empaquetage créent `bin/`.

#### Makefile, autres formats multimédia et messages

Ce qui suit fonctionne de la même façon dans les scripts de construction de v32as, v32cc, v32c++ et v32lua.

* **Quels scripts.** `--build-scripts=sh,bat,make` accepte n'importe lesquels des trois. `--rom-xml` écrit `sh,bat` par défaut. `--build-script-dir=DIR` (ou `--build-script-dir DIR`) les place ailleurs. `--title-opt=TEXT` et `--no-diff-opt-title` fixent le titre de la cartouche optimisée. Les scripts se placent d'abord dans leur propre dossier : on peut les lancer de n'importe où.
* **Le Makefile** (GNU make) reprend les étapes de `Make.sh` : `make` construit, `make clean` supprime ce qui a été construit. Il reconstruit ce qui a changé, en suivant les sources et les en-têtes. Un `Makefile` sans la marque `Generated by v32cc` n'est jamais remplacé.
* **Variables**, dans l'environnement de `Make.sh` / `Make.bat` ou sur la ligne de `make` : `V32CC`, `PACKROM`, `PNG2VIRCON`, `WAV2VIRCON`, `MEDIACONV` et `V32OPT` désignent des programmes ; `V32OPT_FLAGS` remplace `-O3` ; `NO_OPT=1` saute la construction optimisée.
* **Textures et sons.** Les `.png` et `.wav` sont convertis par `png2vircon` et `wav2vircon` des DevTools ; [MEDIAtoVIRCON](https://github.com/wedge1020/MEDIAtoVIRCON) les remplace quand le convertisseur officiel est introuvable, ou toujours avec `FORCE_MEDIACONV=1`. Les autres formats (`.jpg`, `.gif`, `.bmp`, `.tga`, `.webp`, ... pour les textures ; `.mp3`, `.ogg`, `.flac`, `.opus`, ... pour les sons) sont convertis par `MEDIAtoVIRCON`, nécessaire seulement à un projet qui déclare un tel fichier. Dans une construction de BIOS, les sons qu'il convertit reçoivent `--bios` (la limite de son du BIOS). Un `.vtex` ou `.vsnd` ne demande aucune conversion.
* **Noms identiques.** Deux fichiers qui donneraient le même fichier converti (`a.png` et `a.jpg` dans un dossier) deviennent `a.vtex` et `a_2.vtex`.
* **Une étape optimisée qui échoue** est un avertissement, et la cartouche normale est tout de même construite (`make` continue aussi). L'ancien `bin/NOMOpt.v32` est supprimé.

Les messages :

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

## 5. La bibliothèque C

Les programmes pour la console utilisent les en-têtes officiels, qui sont petits et orientés mot. Si vous voulez de l'ISO C
(`printf`, `malloc`, `strtod`, `qsort`, `setjmp`, ...) :

```bash
v32cc --hosted hello.c -o hello.asm
```

`--hosted` cherche les en-têtes de la bibliothèque avant les officiels (là où les deux ont un `string.h`, un `math.h` ou un
`time.h`, celui de la bibliothèque l'emporte ; `video.h`, `input.h` et les autres en-têtes de la console restent disponibles,
et le `time.h` de la bibliothèque déclare toujours `end_frame()`), fixe `NULL` à 0 (sauf si vous donnez `--null`), lie
`libc.v32a` (`libc-std.v32a` avec `--standard`), et fait que le retour de `main` appelle `exit`. Redonnez-le à l'édition de
liens d'objets compilés séparément. La suppression du code mort s'applique toujours : vous ne payez que ce que vous utilisez.

La console n'a ni terminal ni système de fichiers ; la sortie passe donc par un crochet. Un programme qui veut simplement
afficher connecte d'abord le terminal de texte 80x24 de la bibliothèque :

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

À l'exécution, l'écran affiche `Hello, v32cc! 6 * 7 = 42, pi = 3.142` et, en dessous, `[Press START]` (quand `main` retourne
alors que le terminal est utilisé, l'invite de sortie attend START et redémarre la cartouche ; mettez
`v32_exit_prompt = NULL` pour la sauter). Avec `--standard` et `assemble`, le programme est identique (43 704 octets dans les
deux cas). Taille : celui-ci est gros parce que la conversion flottante exacte de `printf` et la police du terminal viennent
avec ; le hello officiel de la section 2 fait 728 octets.

Ce qui s'y trouve (voir [inc/hosted/README.md](../inc/hosted/README.md) et [CONFORMANCE.md](CONFORMANCE.md)) :

| Domaine | Remarques |
|---|---|
| `string.h ctype.h stdlib.h stdio.h math.h time.h setjmp.h errno.h assert.h inttypes.h locale.h signal.h` | fichiers en mémoire pour `fopen` ; `stdout`/`stdin` via des crochets ; `printf`/`scanf` avec flottants ; `malloc` sur une région de RAM ; `qsort`, `strtod` ; mathématiques à partir des instructions de la console |
| `<v32term.h>` | le terminal, la manette et un clavier à l'écran ([`man v32term`](../man/man3/v32term.3)) |
| `<curses.h>` | curses classique sur le terminal, ou sur un tty sous v32nix ([`man v32-curses`](../man/man3/v32-curses.3)) |
| `<v32card.h>` | fichiers sur la carte mémoire derrière `fopen` ([`man v32card`](../man/man3/v32card.3)) |
| couche POSIX | `unistd.h`, `fcntl.h`, `pthread.h`, ... pour les programmes sous un système d'exploitation ; les appels système passent par la porte du noyau quand il y en a un ([POSIX.md](POSIX.md)) |
| `<v32arena.h>` | un allocateur à arènes expérimental ([ARENA.md](ARENA.md)) |
| `<v32tlsf.h>` | un tas expérimental à temps constant ; `--malloc=tlsf` place `malloc`/`free` dessus, avec ou sans `--hosted` ([TLSF.md](TLSF.md)) |
| `--long-long=64` | `long long` sur 64 bits, `int64_t`, `%lld`, `strtoll` (expérimental, [LONGLONG.md](LONGLONG.md)) |
| absents | `complex.h`, `tgmath.h`, `threads.h`, E/S de caractères larges, `double` sur 64 bits |

Pour un programme qui s'exécute sous le noyau **v32nix**, utilisez l'autre variante de la bibliothèque :
`--hosted-libc=v32nix` (la même bibliothèque sans le terminal, avec curses écrivant des séquences d'échappement vers un tty).
C'est `--hosted` plus `libc-v32nix.v32a` ; il n'y a pas de bascule à l'exécution.

`--freestanding` omet les en-têtes officiels, et `--nostdinc` tous ceux du compilateur ; avec eux, vous fournissez vos propres
en-têtes avec `-I`.

Les pages de manuel propres à la bibliothèque : [`v32cc-libc(3)`](../man/man3/v32cc-libc.3) est le point d'entrée, avec
`v32-stdio`, `v32-main`, `v32-heap`, `v32-yield`, `v32-arena`, `v32term`, `v32-curses`, `v32card` ; et une page `vircon32-*(3)`
pour chaque en-tête officiel (`vircon32-video`, `vircon32-audio`, ...). Dans l'arbre, lisez-en une avec
`man -l man/man3/v32cc-libc.3`.

---

## 6. Débogage et optimisation

### Débogage : `-g`

```bash
v32cc -g hello.c -o hello.asm --rom-xml hello.xml --no-build-scripts
v32as -g hello.asm
```

`-g` fait écrire à `v32cc` des marqueurs en commentaires dans l'assembleur (`;@src FILE:LINE` avant chaque instruction, `;@var`
pour les paramètres, variables locales et globales, `;@scope` pour les blocs) et, à côté de la sortie :

| Fichier | Contenu |
|---|---|
| `hello.asm.debug` | `asmfile,asmline,cfile,cline[,function]`, une ligne par instruction : `hello.asm,173,hello.c,5,main` |
| `hello.asm.sym` | les symboles (fonctions `F`, variables `V`, données en lecture seule `R`) au format de `--print-kept` |

Ensuite `v32as -g` lit directement les marqueurs et écrit les fichiers qu'utilise le débogueur, à côté de `hello.vbin` :
`hello.vbin.debug` (adresse, fichier, ligne, fonction), `hello.vbin.vars` (les variables locales comme plages d'adresses, p. ex.
`var,0x20000005,0x2000000B,texture_id,BP+2,int,...`) et `hello.vbin.sym`. Les instructions sont exactement celles d'une
construction sans `-g`. L'ancienne méthode, `v32as -g --map hello.asm.debug hello.asm`, utilise à la place le fichier annexe
`.debug`.

Avec la compilation séparée, donnez `-g` à la compilation et à l'édition de liens (une édition de liens sans lui supprime les
marqueurs). Pas avec `-o -`. Le format des marqueurs est dans [DEBUG.md](DEBUG.md).

Dans **v32sim**, placez ensemble la cartouche et ses fichiers `.vbin.debug` / `.vbin.vars` / `.vbin.sym` ; ils sont trouvés à
côté de la cartouche, et avec le mode source activé (`-L C`, ou `set mode = C`), `step` et `next` avancent par ligne C,
`break FILE:LINE` et `list` fonctionnent, et `locals` montre les variables du cadre sélectionné. Voir le README propre à v32sim
(« Source-Level Debugging ») ; je n'ai pas exécuté v32sim pour cette page.

Notez que les fonctions des en-têtes officiels sont compilées avec votre programme ; un `step` dans `clear_screen` montre donc
des lignes de `video.h` ; une instruction issue d'une macro correspond à la ligne où la macro est utilisée.

### Optimisation : `-O1` et `--emit-hints`

**`v32cc` n'optimise pas.** `-O0`, `-O1`, `-O2`, `-O3` génèrent exactement le même code. L'optimiseur est un programme
distinct, `v32opt`, qui lit l'assembleur ; `v32cc` l'aide en écrivant ce qu'il sait de sa propre sortie sous forme de
commentaires qui commencent par `;@` :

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

Les commentaires disent quelles fonctions sont des feuilles, quels mots de pile ont leur adresse prise (`escapes=`), quels
accès sont volatils (`;@v`), et ce que vous avez demandé à l'optimiseur dans la source. Ils ne changent pas le programme.
`v32opt` lui-même est un outil distinct : le `Make.sh` généré appelle `v32opt -O3 game.asm -o gameOpt.asm` et construit une
seconde cartouche, optimisée, quand `v32opt` est dans le `PATH` (`NO_OPT=1 ./Make.sh` la saute ; `make NO_OPT=1` avec le
Makefile généré). `V32OPT=PATH` utilise un autre v32opt et `V32OPT_FLAGS="-O2"` d'autres options (`-O3` par défaut), dans
l'environnement de `Make.sh` et `Make.bat` ou sur la ligne de commande de `make`, comme dans les scripts qu'écrit v32as. Si une
étape optimisée échoue, `Make.sh` et `Make.bat` affichent un avertissement et construisent tout de même la cartouche normale
(`warning: v32opt failed -- skipping the optimized (Opt) build`), et le Makefile fait de même. Les scripts suppriment d'abord
un ancien `bin/NAMEOpt.v32`, si bien qu'un jumeau présent dans `bin/` provient toujours de cette construction ; le Makefile le
supprime quand il ne construit pas de jumeau (`make NO_OPT=1`, pas de v32opt).

Ce que vous pouvez demander dans la source :

| Dans la source | Effet sur les indications |
|---|---|
| `inline` (mot-clé), `__attribute__((always_inline))` | la fonction est candidate à l'inlining (`always_inline` quelle que soit sa longueur, dans une certaine limite) |
| `__attribute__((noinline))` | jamais inlinée |
| `__attribute__((hot))` / `((cold))` | comme `inline` pour l'inliner et les boucles chaudes / non inlinée, boucles non déroulées |
| `#pragma unroll N`, `#pragma GCC unroll N`, `#pragma unroll`, `#pragma nounroll` | sur le prochain `for` / `while` / `do` : `;@loop unroll=N`, `unroll=full`, `nounroll` |
| `#pragma v32cc loop hot unroll 8` | les deux mots dans un seul pragma |

Avec la compilation séparée, donnez l'option aux deux étapes (`v32cc -c -O1 a.c`, puis `v32cc -O1 a.v32o -o prog.asm`) : les
lignes de fonction sont écrites par la compilation, l'en-tête par l'édition de liens. Tout est dans [HINTS.md](HINTS.md).

---

## 7. Portage depuis le compilateur officiel

### Comme remplaçant direct de `compile`

Avec v32cc installé, vous n'avez pas besoin du compilateur officiel : tout ce que construit le `compile` officiel, v32cc le
construit aussi, et le programme se comporte de la même façon, dès lors que v32cc fonctionne dans son **mode de remplacement
direct**. On l'obtient de l'une de ces deux façons :

* installer, lier ou copier v32cc sous le nom `compile` (`compile.exe` sous Windows), avant l'officiel dans le `PATH` ou à sa
  place, et laisser tels quels les scripts de construction (`Make.sh`, `Make.bat`, un Makefile, un IDE) ; ou
* ajouter `--stock-mode` à une ligne de commande `v32cc`.

```bash
ln -s "$(command -v v32cc)" ~/bin/compile      # Linux / macOS: a link is enough, v32cc still finds its own headers
compile game.c -o game.asm                      # exactly as before
assemble game.asm -o game.vbin

v32cc --stock-mode game.c -o game.asm           # the same, by option
```

Le mode reprend la ligne de commande, la sortie et le dialecte du compilateur officiel, partout où ils diffèrent du C ou des
valeurs par défaut propres à v32cc (v32cc(1), section COMPATIBILITÉ AVEC LE COMPILATEUR OFFICIEL, en donne la liste
complète) :

| | le compilateur officiel, et v32cc sous le nom `compile` | v32cc sous son propre nom |
|---|---|---|
| `Texture* a, b;` | deux pointeurs | `a` un pointeur, `b` une `Texture` (C) |
| `struct P {...}; P p;` (une étiquette utilisée comme nom de type) | accepté (les en-têtes officiels le font : `date_info`, `malloc_block`) | accepté aussi, et sans bruit dans les en-têtes du compilateur ; `-Wall` (catégorie `tag-as-type`) avertit dans vos fichiers : écrivez `struct P` |
| `a == b` sur des structures | les compare mot par mot | une erreur (C) |
| `(B += 17) = x` | affecte `B` | une erreur (C) |
| `int c = f(1);` au niveau du fichier | s'exécute au démarrage, avant `main` | une erreur : pas une constante (C) |
| `const int N = 100; int x = N;` au niveau du fichier | s'exécute au démarrage (un objet `const`, y compris un objet `const` initialisé ainsi ; pas comme taille de tableau) | une erreur : un objet `const` n'est pas une expression constante (C) |
| `-8 >> 1`, `x >> n` sur un `int` | logique : 2147483644 | arithmétique : -4 (C, comme gcc) |
| `010`, `'\0'` | dix, `'0'` (avec un avertissement) | huit, 0 |
| constantes flottantes | arrondies à six décimales, comme les écrit le compilateur officiel | exactes |
| `(int*)0`, `sizeof "abc"` | adresse 0 (pas `NULL`), 1 | `NULL`, 4 |
| globales `const`, globales inutilisées, la première adresse | en RAM, conservées, 0 | en ROM, supprimées, 1 |
| `-c`, la syntaxe d'assembleur | ignoré, `--standard` | compiler seulement, la syntaxe de v32as |
| `#include "Defines.h"` écrit `"defines.h"`, ou avec `\` | trouvé, comme sous Windows | trouvé seulement tel qu'écrit (`\` fonctionne) |

Tout le reste de v32cc reste disponible dans ce mode (C standard au-delà du dialecte officiel, `?:`, `static`, `-Wall`,
`--asm-syntax=enhanced`, ...) : un programme peut donc dépasser le dialecte officiel sans le quitter. Sous son propre nom,
v32cc est inchangé : les projets construits sur son C (v32c++, V32DOS, v32nix) ne sont pas affectés par le mode.

`make realcheck` (ci-dessous) vérifie tout cela contre le compilateur officiel.

### Ce qui se transpose sans changement

* Les en-têtes officiels (`video.h`, `audio.h`, `input.h`, `time.h`, `math.h`, `string.h`, `memcard.h`, `misc.h`), livrés sans modification dans `vircon32/` et sur le chemin par défaut.
* La convention d'appel et le code de démarrage officiels ; les blocs `asm { "..." }` écrits à la main, avec `{x}` pour une variable et `{&x}` pour l'étiquette d'une globale ou d'une fonction. Un bloc peut définir des étiquettes, simples (`again:`, qui doit alors être unique dans le programme) ou locales à la fonction (`.again:`).
* Les fichiers de données `embedded`, et la syntaxe de déclarateur officielle (`int[40] table;`).
* `NULL` vaut **-1**, et un pointeur est vrai quand il n'est pas `NULL`, comme dans le compilateur officiel. `--null 0` le change.
* Comportement des programmes : le `hello.c` d'un programme officiel (avec `void main`) compilé par `compile` + `assemble` et par `v32cc --standard` + `assemble` a dessiné exactement les mêmes
  commandes GPU sur 400 images. L'assembleur n'est pas identique octet pour octet (996 contre 772 octets) : le compilateur officiel garde toutes les globales, même inutilisées, et certaines fonctions d'en-tête que rien n'appelle ; `v32cc` lie le programme entier et élimine les deux.
* La ligne de commande : `-o`, `-b`, `-v`, `-w`, `-g` signifient ce qu'ils signifient pour `compile`. `-s`, `-S` et `--debugmode` sont acceptés et ignorés.

### Ce qui peut piquer

| Officiel | v32cc | Que faire |
|---|---|---|
| `-c`, `-O1`..`-O3`, `-Wall` sont acceptés et ignorés | `-c` signifie **compiler seulement, écrire un `.v32o`** (pas de `.asm`) ; `-O1` et au-delà écrivent des indications (commentaires) ; `-Wall` active les avertissements | retirez `-c` des scripts écrits pour `compile`, ou lancez v32cc sous le nom `compile` (ci-dessus) ; le reste est inoffensif |
| l'`assemble` officiel | ne lit que la sortie `--standard` ; `v32as` lit les deux | passez `--standard` si vous gardez `assemble` (sous le nom `compile`, c'est le défaut) |
| `main` ne doit pas renvoyer de valeur (`error: in this compiler, function "main" cannot return any value`) | accepte `int main` ; un programme qui se construit avec `v32cc` peut donc ne pas se construire avec `compile` | gardez `void main` si vous construisez encore avec les deux |
| chaque globale est conservée, la RAM commence à 0 | les fonctions mortes et les globales inutilisées sont supprimées ; les globales commencent à l'adresse RAM 1 (`--data-base`), si bien que l'adresse 0 reste le pointeur nul | `--keep-data` conserve les globales ; `--data-base 0` donne la disposition officielle (les deux sont le défaut sous le nom `compile`) |
| un pointeur stocké dans un `int`, ou l'inverse, sans conversion explicite est une erreur | accepté ; `-Wint-conversion` (désactivé par défaut) avertit | ajoutez la conversion ; `--warn-error=int-conversion` en fait une erreur |
| `char`, `short` et `long` sont lus comme `int` : un mot, sans bouclage | un `char` simple est un mot entier qui ne boucle pas, mais `short`, `unsigned short`, `signed char`, `unsigned char` et `int8_t`..`uint16_t` bouclent à 16 / 8 bits (toujours un mot chacun) | vérifiez le code qui stocke des valeurs dans des `short` ; voir plus bas |
| les globales non initialisées valent zéro, ce qui n'est pas `NULL` | pareil | initialisez vos pointeurs (`int* p = NULL;`), comme doivent le faire les programmes officiels |
| pas de `#texture`, `#sound`, `#title`, `#version` ; un XML écrit à la main | les directives (section 4) | facultatif ; les programmes officiels les ignorent |
| le préprocesseur officiel : `#include`, `#define`, `#undef`, conditionnelles, `#error`, `#warning` | tout cela, plus `#pragma`, `#embed`, `__has_include`, ... | rien à faire |

Les programmes de v32c++ / V32DOS utilisent la convention `NULL == 0` : `--target-compat=v32cxx` (ou `--null 0`) la
sélectionne. N'utilisez `--null 0` que pour du code écrit pour elle, et la même valeur pour chaque fichier d'un programme : les
en-têtes officiels eux-mêmes (le `malloc` de `misc.h`) sont écrits pour -1. `--hosted` implique 0 pour vous.

### Vérifier v32cc contre le compilateur officiel : `make realcheck`

`make realcheck` (dans l'arbre des sources) exécute les programmes de test propres au compilateur officiel,
`DevelopmentTools/CCompiler/Tests` du dépôt [ComputerSoftware](https://github.com/vircon32/ComputerSoftware), à travers les
deux compilateurs. Il utilise une copie donnée par `CS=`, ou `../ComputerSoftware` / `../ComputerSoftware.git` à côté de
l'arbre de v32cc, et sinon la clone (`git clone --depth 1`) dans `build/work/realcheck`. Il en construit le `compile` et
l'`assemble` officiels avec `g++` (sans SDL), compile chaque test avec le `compile` officiel et avec v32cc lancé sous le nom
`compile`, assemble les deux avec l'`assemble` officiel et, quand le `vrun` de v32sim est trouvé (`VRUN=`, ou via
`V32SIM_HOME`, `../v32sim`), exécute les deux et compare leur RAM. Le résultat de chaque test est comparé à
`tests/realcheck_expect.txt`, qui donne la raison de chaque différence ; sur le dépôt officiel au 2026-11-25, 32 des 36
programmes que construisent les deux compilateurs se comportent de la même façon, et les huit autres y sont expliqués.

```bash
make realcheck                                   # finds or clones ComputerSoftware
make realcheck CS=~/src/ComputerSoftware          # a checkout of your own
make realcheck REALCHECK_FLAGS=--update           # record new outcomes (after checking them)
```

`tests/difftest.py` est la forme plus ancienne, de plus bas niveau : vos propres programmes contre le compilateur officiel.

```bash
python3 tests/difftest.py STOCKBIN VRUN V32CC WORKDIR tests/stock/*.c     # STOCKBIN: the folder with the stock compile and assemble
```

Face à la suite de tests propre au compilateur officiel (`make realcheck`, section 7) : 32 des 36 programmes que construisent
les deux compilateurs se comportent de la même façon ; `tests/realcheck_expect.txt` explique le reste.

---

## 8. Limites connues

* **Tout est un mot de 32 bits.** `sizeof(char) == sizeof(short) == sizeof(int) == sizeof(long) == sizeof(long long) == sizeof(double) == 1`, et il en va de même de tout pointeur ; `sizeof` compte des mots,
  une différence de pointeurs est une différence de mots, `CHAR_BIT` vaut 32. Les chaînes sont des tableaux de mots (d'où `int*` dans les en-têtes officiels). Les octets d'un format de fichier ou d'un paquet réseau doivent être empaquetés et dépaquetés à la main.
* **`long long` fait 32 bits** (catégorie d'avertissement `long-long`) sauf si chaque fichier est construit avec `--long-long=64` ([LONGLONG.md](LONGLONG.md)) ; `int64_t`, `uint64_t`, `intmax_t` sont alors des typedefs silencieux de 32 bits. `double` et `long double` sont le même flottant de 32 bits que `float`
  (`DBL_DIG` vaut 6).
* **Types étroits :** un `char` simple ne boucle jamais ; `short`, `signed char`, `unsigned char` et les types à largeur fixe de 8/16 bits bouclent (`short s = 70000` donne 4464) mais occupent un mot entier. `limits.h` leur donne
  leurs limites de 8/16 bits (`UCHAR_MAX` 255, `SHRT_MAX` 32767, ...), tandis que `CHAR_BIT` reste 32 et que `CHAR_MIN`/`CHAR_MAX` couvrent la plage d'un `int` ([CONFORMANCE.md](CONFORMANCE.md)).
* **Les largeurs de champs de bits ne sont pas imposées** (catégorie d'avertissement `bitfield`). Le code de démarrage met les variables globales à zéro, comme le veut le C, quoi qu'un BIOS ait laissé en RAM (`--no-clear-globals` l'enlève ; avec `--data-after-text` et `--pic-data`, c'est le chargeur qui le fait). La division par zéro déclenche un piège du CPU.
* **Non pris en charge :** tableaux de longueur variable, `_Complex`, `_BitInt`, `goto` calculé, `asm` au niveau du fichier, `asm` étendu GNU, `alloca`, `#include_next`, `<threads.h>`. `_Alignas` est analysé et ignoré. Les paramètres
  inconnus de `#embed` et les fonctions intrinsèques `__atomic_*` inconnues sont des erreurs.
* **Dialecte :** `__STDC_VERSION__` vaut `199901L` et il n'y a pas d'option `-std=` ; `true`, `false` et `bool` sont toujours définis. v32cc ne prétend à la conformité à aucune édition de l'ISO C
  ([CONFORMANCE.md](CONFORMANCE.md) dit exactement où il s'en écarte).
* **Objets :** liés à la version du compilateur ; un objet en syntaxe enrichie ne peut pas être lié dans un programme `--standard` ; les fichiers incorporés sont lus à l'édition de liens depuis le
  chemin enregistré.
* **La construction par étapes** (`v32cpp`, `v32cc1`, `v32ld`, `v32cc-driver` ; [STAGES.md](STAGES.md)) donne les mêmes objets et le même assembleur, mais le pilote refuse `--build-scripts`, passe les options `-O...` à chaque étape
  (si bien que `-Os` est rejeté par la première étape), et exige un hôte POSIX. Ces programmes sont construits par `make stages` et `make driver` et ne font pas partie d'une installation de version publiée.
* **Les threads** de la bibliothèque n'ont été vérifiés que contre un faux noyau ; `strtok`, `localtime`, `rand` et `getenv` gardent un état statique non protégé. La bibliothèque elle-même est compilée sans `--yield-points`.

Plus de détails dans [`NOTES.md`](../NOTES.md) (état et liste des choses à faire), [`CHANGES.md`](../CHANGES.md) (historique), et les notes de conception : [DESIGN.md](DESIGN.md), [OBJECT-FORMAT.md](OBJECT-FORMAT.md), [TOOLS.md](TOOLS.md), [MEMORY.md](MEMORY.md).
