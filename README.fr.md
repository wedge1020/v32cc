[English](README.md) | [Español](README.es.md) | **Français** <!-- langlinks -->

# v32cc

Un compilateur C pour la console de fantaisie [Vircon32](https://www.vircon32.com), écrit en C. Il prend la place de l'outil
officiel `compile` : il lit le dialecte C de Vircon32 que lit le compilateur officiel, et bien plus de C standard au-delà, et
écrit de l'assembleur pour `v32as` ou pour l'`assemble` officiel. Les programmes écrits pour le compilateur officiel se
construisent sans modification, avec les en-têtes officiels.

**Guide de l'utilisateur :** [docs/USAGE.fr.md](docs/USAGE.fr.md) : installation, une première cartouche, projets à plusieurs
fichiers, indications de cartouche, la bibliothèque C, débogage et portage depuis le compilateur officiel. **Toutes les
options :** `man v32cc` ([man/fr/man1/v32cc.1](man/fr/man1/v32cc.1) en français, [man/man1/v32cc.1](man/man1/v32cc.1) en
anglais).

`v32cc --version` affiche `20270101-release`. La version est définie une seule fois, sous le nom `V32CC_VERSION` dans
`inc/v32cc.h` ; `make version VERSION=...` l'inscrit dans les pages de manuel et dans ces documents.

*Les liens vers `docs/USAGE.md` pointent ici vers la traduction française `docs/USAGE.fr.md` ; les autres documents
(`docs/*.md`, `NOTES.md`, `CHANGES.md`, `inc/hosted/README.md`) restent en anglais.*

---

## Table des matières

- [Pour commencer](#pour-commencer)
- [En quoi v32cc diffère du compilateur officiel](#en-quoi-v32cc-diffère-du-compilateur-officiel)
- [Ce qu'il fait](#ce-quil-fait)
- [Limites connues](#limites-connues)
- [Le compilateur comme chaîne de traitement](#le-compilateur-comme-chaîne-de-traitement)
- [Pages de manuel](#pages-de-manuel)
- [Tests](#tests)
- [Versions publiées](#versions-publiées)
- [Documentation complémentaire](#documentation-complémentaire)

---

## Pour commencer

### Depuis une version publiée

Téléchargez le zip correspondant à votre système depuis la page Releases du projet et décompressez-le dans votre dossier
`v32tools` de Vircon32 (`/usr/local/Vircon32/v32tools`, ou `C:\Program Files\Vircon32\v32tools` sous Windows), celui qui
contient les DevTools officiels. Tout ce qu'il ajoute porte le nom de v32cc ; il se place donc à côté de v32as, v32lua et des
autres outils (des ensembles tels que la collection v32tools ou les ExtendedDevTools de Vircon32 peuvent tous les installer
ensemble). Le zip contient :

```
v32tools/
    v32cc[.exe]
    include/v32cc/          headers: freestanding (stdint.h, ...), hosted/ (the C library), vircon32/ (the stock headers)
    library/v32cc/          libc.v32a, libc-std.v32a, libc-v32nix.v32a, libc-v32nix-std.v32a
    docs/v32cc/             this README, docs/*.md, and the man pages under man/man1 and man/man3
```

v32cc trouve ses en-têtes et ses bibliothèques à côté de lui-même ; le dossier peut donc se trouver n'importe où ; mettez-le
dans votre `PATH`. Pour lire le manuel : `man -l docs/v32cc/man/man1/v32cc.1`, ou ajoutez `docs/v32cc/man` à `MANPATH`.

Pour assembler, il vous faut aussi `v32as` (un projet distinct, et la cible par défaut) ou l'`assemble` officiel (avec
`--standard`), ainsi que les DevTools officiels (`packrom`, `png2vircon`, `wav2vircon`) pour fabriquer des cartouches.

### Depuis les sources

Un compilateur C99 et `make` suffisent (CMake 3.13+ fonctionne aussi) :

```
make                    # bin/v32cc and the C library (bin/lib/libc*.v32a); runs in place, no install needed
make check              # the cheap self-test (needs python3; no console or stock tools)
make install            # ~/.local/lib/v32cc, a link in ~/bin, man pages in ~/.local/share/man
make sysinstall         # /usr/local/bin/v32cc, headers and libraries under /usr/local/Vircon32/v32tools (may need sudo)

cmake -S . -B build-cmake && cmake --build build-cmake      # the same with CMake
```

Le commentaire d'en-tête du Makefile liste toutes les cibles ; `PREFIX`, `VROOT`, `MANDIR` et `DESTDIR` peuvent être définis
pour le paquetage. `DEST_LANG=en|es|fr` (`en` par défaut) choisit la langue des documents et des pages de manuel de la section 1
qu'installent `make install` et `make sysinstall`, sous leurs noms habituels : `make sysinstall DEST_LANG=fr`. Ce qui n'a pas de
traduction est installé en anglais ; les pages de la bibliothèque (section 3) n'existent qu'en anglais.

### Un premier programme

```
v32cc game.c -o game.asm                 # one step, like `compile`
v32as game.asm                           # -> game.vbin

v32cc --standard game.c -o game.asm      # or assembly for the stock assembler
assemble game.asm -o game.vbin

v32cc -c a.c; v32cc -c b.c               # separate compilation: a.v32o, b.v32o
v32cc a.v32o b.v32o libx.v32a -o game.asm
```

Ajoutez des lignes `#title "My Game"` et `#texture "sprites.png"` à la source et `--rom-xml game.xml` à la ligne de
commande, et v32cc écrit aussi la définition de ROM pour `packrom` ainsi que des scripts `Make.sh` / `Make.bat` qui
construisent toute la cartouche. Voir [docs/USAGE.fr.md](docs/USAGE.fr.md). Un dossier manquant dans le chemin d'une sortie (`-o obj/game.asm`, `--rom-xml out/game.xml`, `-MF`) est créé.

## En quoi v32cc diffère du compilateur officiel

* **C standard.** `static`, `unsigned`, `volatile`, `inline`, l'opérateur `?:`, les expressions `#if` / `#elif`, les fonctions
  variadiques, les structures et unions passées et renvoyées par valeur, les initialiseurs désignés, les littéraux composés,
  `_Static_assert`, `_Generic`, `<stdatomic.h>` et les extensions GNU (expressions-instructions, `__attribute__`,
  désignateurs d'intervalle, définitions K&R). Ce qui est couvert de C89 à C23 se trouve dans
  [docs/CONFORMANCE.md](docs/CONFORMANCE.md).
* **Plusieurs fichiers.** Plusieurs sources dans une seule commande, ou compilation séparée en objets `.v32o` et archives
  `.v32a` avec fichiers de dépendances (`-MD`). L'édition de liens supprime le code mort et signale, avec fichier et ligne,
  les symboles non définis, en double ou dont la qualification `const` ne concorde pas.
* **Indications de cartouche.** `#title`, `#version`, `#texture`, `#sound` dans la source ; `--rom-xml` écrit la définition de
  ROM de `packrom` et `--build-scripts` les scripts (`Make.sh`, `Make.bat`, un `Makefile`) qui convertissent les ressources (PNG et WAV, ou d'autres formats avec MEDIAtoVIRCON) et empaquettent la cartouche.
* **Cartes de tuiles.** `#tilemap LEVEL "level.tmx"` fait d'une couche d'une carte Tiled le tableau `LEVEL[y][x]` en ROM, avec
  `LEVEL_WIDTH`, `LEVEL_HEIGHT` et la taille des tuiles en macros ; aucune conversion. Un `.vmap` déjà converti
  convient aussi : `"ground.vmap" WIDTH [HEIGHT]` ([docs/USAGE.fr.md](docs/USAGE.fr.md), section 4).
* **Musique et effets sonores depuis un fichier `.tone`.** `#tone tunes "music.tone"` ajoute V32SYNTH : instruments,
  morceaux et effets écrits en MML qu'un petit lecteur joue note par note sur la SPU (`synth_play(tunes_theme)`,
  `synth_update()` à chaque image), quelques Ko au lieu de longs enregistrements VSND ([docs/SYNTH.md](docs/SYNTH.md)).
* **Indications pour l'optimiseur.** v32cc n'optimise pas. `-O1` et au-delà (ou `--emit-hints`) annotent l'assembleur avec ce
  que le compilateur sait, à l'intention de l'optimiseur distinct `v32opt` ; la source peut en demander davantage avec
  `#pragma unroll`, `inline` et `__attribute__((always_inline, hot, cold))` ([docs/HINTS.md](docs/HINTS.md)).
* **Une bibliothèque C** (`--hosted`) et une couche POSIX pour les programmes sous v32nix (voir plus bas).
* **Informations de débogage** pour `v32sim` (`-g`), catégories d'avertissements, deux dialectes d'assembleur.

Conservés du compilateur officiel : les en-têtes officiels, non modifiés et sur le chemin par défaut ; les blocs
`asm { "..." }` ; les fichiers de données `embedded` ; la convention d'appel et le code de démarrage officiels ; `NULL` vaut
-1 et un pointeur est vrai lorsqu'il n'est pas `NULL` (`--null 0` le change, `--hosted` utilise 0). Toutes les options du
`compile` officiel sont acceptées.

**Il remplace le compilateur officiel.** Lancé sous le nom `compile` (un lien ou une copie portant ce nom) ou avec
`--stock-mode`, v32cc construit ce que construit le compilateur officiel, et les programmes se comportent de la même façon :
il reprend la ligne de commande, la sortie et le dialecte du compilateur officiel là où ils diffèrent du C (`Texture* a, b`
déclare deux pointeurs, les structures se comparent avec `==`, les globales peuvent avoir des initialiseurs à l'exécution,
`>>` est logique, les constantes flottantes sont arrondies comme l'écrit le compilateur officiel, ...). Les scripts de
construction existants fonctionnent alors sans modification, et le `compile` officiel n'est plus nécessaire
([docs/USAGE.fr.md](docs/USAGE.fr.md), section 7, donne le tableau complet). Sous son propre nom, v32cc compile du C, sans
changement, pour les projets qui s'appuient sur lui.

`make realcheck` vérifie cela contre le compilateur officiel (il trouve une copie de ComputerSoftware à côté de l'arbre, ou la
clone, et construit les outils officiels) : les programmes de test du compilateur officiel s'exécutent de façon identique, sauf
un qui stocke des adresses de fonctions, lesquelles diffèrent parce que le code est agencé autrement. `make realcheck CORPUS=1`
rejoue les scripts de construction de vircon32/ConsoleSoftware et de vircon32/CommunityContent : les 75 programmes que le
compilateur officiel construit se construisent tous en mode de remplacement direct, et les 69 qui s'exécutent comme programmes
de cartouche émettent exactement les mêmes commandes GPU et SPU sur 240 images.

## Ce qu'il fait

* Le dialecte officiel, les constructions C au-delà de celui-ci (ci-dessus) et `#embed`.
* Édition de liens de programme entier avec suppression du code mort, ou **compilation séparée** en objets `.v32o` et archives
  `.v32a` ([docs/OBJECT-FORMAT.md](docs/OBJECT-FORMAT.md)).
* Deux dialectes d'assembleur : celui par défaut (enrichi) utilise les fonctionnalités de `v32as` (étiquettes `.local`,
  opérandes `label+N`) ; `--standard` n'écrit que ce que lit l'`assemble` officiel. Les deux s'assemblent en programmes
  identiques.
* Tables de sauts pour les `switch` denses, accès à décalage constant aux données de la ROM, conversions non signées et
  flottantes, débordement de registres vers la pile pour les expressions profondes, `__atomic_*` / `__sync_*` et
  `<stdatomic.h>`.
* `-g` écrit des marqueurs `;@src` / `;@var` / `;@scope` dans l'assembleur ([docs/DEBUG.md](docs/DEBUG.md)) ainsi que les
  fichiers `FILE.asm.debug` (`asmfile,asmline,cfile,cline[,function]`, comme l'officiel) et `FILE.asm.sym` ; `v32as -g` les
  transforme en le fichier adresse-vers-ligne-C que lit `v32sim`.
* Une **bibliothèque C** (`--hosted`) : `string.h ctype.h stdlib.h stdio.h math.h time.h setjmp.h errno.h assert.h` et plus,
  construite par v32cc lui-même en une archive. La console n'a ni terminal ni système de fichiers ; `stdout` passe donc par un
  crochet et les fichiers vivent en mémoire (voir [inc/hosted/README.md](inc/hosted/README.md)), avec en plus, pour les
  programmes sur la console, un terminal de texte, curses, des fichiers sur carte mémoire et `scanf` (même fichier). Sous un
  système d'exploitation, la bibliothèque dispose d'une **couche POSIX** (appels système par la porte du noyau ;
  [docs/POSIX.md](docs/POSIX.md)). `<v32arena.h>` est un allocateur à arènes expérimental
  ([docs/ARENA.md](docs/ARENA.md)), et `<v32tlsf.h>` un tas expérimental à temps constant que `--malloc=tlsf` place derrière
  `malloc`/`free` ([docs/TLSF.md](docs/TLSF.md)). `--long-long=64` fait passer `long long` à 64 bits
  ([docs/LONGLONG.md](docs/LONGLONG.md)).
* **Deux variantes de bibliothèque.** `libc.v32a` (et `libc-std.v32a` pour `--standard`) est destinée à la console nue :
  curses dessine sur l'écran `v32term`. `libc-v32nix.v32a` (et `-std`) est destinée aux programmes exécutés sous le noyau
  v32nix : la même bibliothèque sans le terminal, curses écrivant des séquences d'échappement d'adressage du curseur vers un
  tty et le lisant par termios. On la choisit avec `--hosted-libc=v32nix` ; il n'y a pas de bascule à l'exécution. `make` les
  construit toutes les quatre.
* **Auto-hébergement** : v32cc compilé par v32cc s'exécute sur la console (dans l'émulateur) et compile des fichiers C en les
  mêmes objets que la construction sur l'hôte (`tests/selfhost.py`).
* Les avertissements ont des catégories (`--list-warnings`) : `--warn-error` ou `--warn-error=kind,-kind`, `-Wkind`,
  `-Wno-kind`. `--yield-points[=N]` insère des contrôles de préemption pour un ordonnanceur (entrée de fonction, retours de
  boucle ; `no_yield` en dispense).
* Conventions pour le code de système d'exploitation : `main(argc, argv)` rempli par un crochet `v32_main_args`,
  `v32_main_exit(status)`, fonction d'entrée `-e`, conservation des symboles `-k`, `--data-base`, `--data-after-text`,
  `--asm-objects` (édition de liens avec des modules écrits à la main via `v32as -C`) et `--ffi-c-heap` pour du C appelé
  depuis v32lua.

`v32cc --help` liste toutes les options.

## Limites connues

* Chaque type tient en un mot de 32 bits, donc `sizeof(char) == sizeof(int) == sizeof(long long) == sizeof(double) == 1` ;
  `long long` fait 32 bits, et `double` est un flottant de 32 bits.
* Un `char` simple est un mot entier et ne boucle pas (`signed char`, `unsigned char`, `short`, `unsigned short` et
  `int8_t`..`uint16_t` bouclent, mais occupent tout de même un mot).
* Le code de démarrage met les variables globales à zéro, comme le veut le C, quoi qu'un BIOS ait laissé en RAM (`--no-clear-globals` l'enlève ; avec `--data-after-text` et `--pic-data`, c'est le chargeur qui le fait). La division par zéro déclenche un piège du CPU.
* Non pris en charge, avec un diagnostic : `asm` au niveau du fichier, `goto` calculé et adresses d'étiquettes (`&&label`).
  `_Alignas` est vérifié puis ignoré (chaque objet occupe un nombre entier de mots).
* La bibliothèque C n'a derrière elle ni console réelle ni système de fichiers, sauf si l'environnement en fournit.

[NOTES.md](NOTES.md) contient la liste complète et la liste des choses à faire.

## Le compilateur comme chaîne de traitement

`make stages` construit aussi `v32cpp`, `v32cc1` et `v32ld` (préprocesseur, partie avant + générateur de code, éditeur de
liens) à partir des mêmes sources, et `make driver` construit `bin/v32cc-driver`, qui a la ligne de commande de `v32cc` et les
lance comme processus : `v32cpp -E x.c | v32cc1 -c - -o x.v32o`, puis `v32ld`. `-` désigne l'entrée standard, `-o -` la sortie
standard, `-E` écrit des marqueurs `# line "file"`, `--stats` affiche l'utilisation de la mémoire. Voir
[docs/STAGES.md](docs/STAGES.md). Les zips de versions publiées ne contiennent que le `v32cc` tout-en-un.

## Pages de manuel

`man/man1` contient les pages de manuel des outils (`v32cc`, `v32cpp`, `v32cc1`, `v32ld`) et `man/man3` celles de la
bibliothèque et des en-têtes Vircon32 ; la traduction française des pages de `man1` se trouve dans `man/fr/man1`. Lisez-en une
dans l'arbre avec `man -l man/man1/v32cc.1` (ou `man -l man/fr/man1/v32cc.1` en français) ; `make man-install` (ou
`make install`, qui utilise `~/.local/share/man`, ou `make sysinstall`, qui utilise `$(PREFIX)/share/man`) les installe ;
`make mancheck` les passe au contrôle de style.
Les pages de la section 1 existent aussi en espagnol (`man/es/man1`) et en français (`man/fr/man1`) ; `make install DEST_LANG=fr`
installe celles-ci sous les noms habituels.

## Tests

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

`make test` accepte `ASSEMBLE=`, `VRUN=` et `V32AS=` (voir le Makefile). `ASSEMBLE` est l'`assemble` officiel (il se construit
sans SDL si `SDL.h` est remplacé par un bouchon, car il ne s'en sert que pour le chemin de base) et `VRUN` est le `vrun` de
v32sim (`tools/oracle/bin/vrun`, une enveloppe autour de son unique exécuteur sans interface `v32orun` ; v32cc ne garde aucun
exécuteur à lui) : `make vrun CS=/path/to/ComputerSoftware` construit les outils oracle de v32sim, dont l'`assemble` et le
`compile` officiels, via `V32SIM_HOME` (par défaut `../v32sim`, puis `../v32sim-project`, `~/.local/lib/v32sim`,
`~/share/v32sim`). Le Makefile définit `PYTHONDONTWRITEBYTECODE` ; lancer les tests ne laisse donc aucun `__pycache__`.

## Versions publiées

Les versions sont construites par GitHub Actions (`.github/workflows/release-builds.yml`, lancé à la main depuis l'onglet
Actions) : la bibliothèque C est construite et `make check` exécuté une fois sous Linux, puis le compilateur est construit pour
Windows, macOS et Linux (x86_64, arm64, Raspberry Pi) et, si elles réussissent, pour OpenBSD et Haiku. Chaque construction
native exécute `scripts/smoke_test.sh` à partir de la disposition du zip et doit écrire, octet pour octet, la même sortie que
la construction Linux. Une exécution `release` produit une version brouillon avec les zips, `SHA256SUMS.txt` et le texte de
`.github/release-notes.md`. `.github/workflows/ci.yml` lance les vérifications légères à chaque push.

**Zips de publication sur votre propre ordinateur.** `make release-build` crée le zip de publication de ce système, le
teste et le place dans `build/dist/`, comme le workflow de publication ; `make release-upload` l'ajoute à la version
publiée sur GitHub, avec sa somme de contrôle (il demande d'abord, et a besoin de `gh`). C'est pour quand GitHub n'a
pas de Mac libre : les zips macOS du workflow sont facultatifs. Sur un Mac, `MAC_ARCH=x86_64` ou `arm64` crée celui de
l'autre type. `make archive` copie aussi ces zips dans `../`.

Pour publier une version : `make version VERSION=YYYYMMDD` (sans `-dev` ; `V=` fonctionne toujours), ajouter l'entrée à
CHANGES.md, valider (commit), lancer le workflow avec `build_type: release`, relire le brouillon, publier ; puis
`make version VERSION=<suivante>-dev`. `make version` seul réinscrit partout la version actuelle de l'en-tête. `make archive` (qui nettoie d'abord)
écrit les sources dans `../v32cc-project-YYYYMMDD.zip`, la date étant celle de la version.

## Documentation complémentaire

* [docs/USAGE.fr.md](docs/USAGE.fr.md) : le guide de l'utilisateur.
* [docs/DESIGN.md](docs/DESIGN.md) : comment fonctionne le compilateur, l'ABI, et les décisions qui la sous-tendent.
* [docs/CONFORMANCE.md](docs/CONFORMANCE.md) : ce que couvrent le langage et la bibliothèque, et où ils diffèrent des normes C et des outils officiels.

Le README, `docs/USAGE.md` et les pages de manuel de la section 1 (`man/man1`) existent aussi en espagnol et en français (`README.es.md`, `README.fr.md`, `docs/USAGE.es.md`, `docs/USAGE.fr.md`, `man/es/man1`, `man/fr/man1`). Les autres documents de `docs/` (notes de conception, conformité, formats) et les pages de manuel de la bibliothèque (section 3) n'existent qu'en anglais.
* [docs/HINTS.md](docs/HINTS.md) : `-O1` / `--emit-hints`, les commentaires `;@` qui indiquent à `v32opt` la convention d'appel, quels mots de pile ont leur adresse prise et quels accès sont volatils ; ainsi que ce que la source demande à l'optimiseur (`#pragma unroll` / `nounroll`, `inline`, `__attribute__((always_inline, hot, cold))`).
* [docs/OBJECT-FORMAT.md](docs/OBJECT-FORMAT.md) : objets, archives et fonctionnement de l'édition de liens.
* [docs/TOOLS.md](docs/TOOLS.md) : ce que v32cc attend de `v32as`, `v32sim`, `V32DOS`, `v32nix`, `v32lua`, et ce qu'il leur fournit.
* [docs/POSIX.md](docs/POSIX.md) : la couche POSIX, et curses sur la cartouche et sur v32nix.
* [docs/ARENA.md](docs/ARENA.md) : `<v32arena.h>`, un allocateur à arènes expérimental pour les programmes (et pour le C derrière la FFI de v32lua).
* [docs/TLSF.md](docs/TLSF.md) : `<v32tlsf.h>` et `--malloc=tlsf`, un tas expérimental à temps constant avec un `free` vérifié.
* [docs/LONGLONG.md](docs/LONGLONG.md) : `--long-long=64`, un `long long` expérimental sur 64 bits, et ce qui sépare encore v32cc du C99.
* [docs/MEMORY.md](docs/MEMORY.md), [docs/STAGES.md](docs/STAGES.md), [docs/DEBUG.md](docs/DEBUG.md) : l'utilisation de la mémoire par le compilateur, la chaîne en trois étapes, la sortie de débogage de `-g`.
* [NOTES.md](NOTES.md) : état actuel, limites connues et liste des choses à faire. [CHANGES.md](CHANGES.md) : l'historique daté, du plus récent au plus ancien.

Publié sous la licence de [LICENSE](LICENSE). Les en-têtes Vircon32 officiels de `inc/vircon32` sont sous leur propre licence
(BSD à 3 clauses, `inc/vircon32/LICENSE.md`).
