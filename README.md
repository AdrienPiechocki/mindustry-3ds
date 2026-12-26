# Mindustry 3DS

Portage homebrew **non officiel** de [Mindustry](https://github.com/Anuken/Mindustry) (Anuken) pour Nintendo
3DS / 2DS, écrit en C avec libctru et citro2d. Ce projet n'est ni affilié à l'auteur du jeu, ni à Nintendo.

Si le jeu vous plaît, soutenez l'original : <https://anuken.itch.io/mindustry>.

## Ce qui est jouable

- La campagne de Serpulo (secteurs nommés et numérotés) et celle d'Erekir, avec leurs objectifs, leurs vagues,
  leurs scripts et l'arbre de recherche.
- Les blocs, liquides, courant, chaleur, charges, unités (et le mode commandement), bases ennemies et leur
  logistique, secteurs contestés, météo, brouillard de guerre.
- Les processeurs logiques (**mlog**), mémoires, messages et écrans ; les schémas.
- Sons, musique, anglais et français, réglages et sauvegardes sur la carte SD.

**Pas portés :** le multijoueur, les mods, les parties personnalisées, l'éditeur de cartes, l'écran en tuiles et
les toiles.

**Écarts connus :** le drone ne subit pas les effets d'état, l'électrocution des unités mouillées n'est pas faite,
les transporteurs ne vont pas chercher leur cible seuls, et les bases ennemies déduisent leur réseau de la carte.
C'est un projet jeune : d'autres différences sont probables, et tout n'a pas été essayé sur console.

## Installer

Il faut une console avec du homebrew (voir <https://3ds.hacks.guide/fr_FR/>). Les fichiers sont dans les
[releases](../../releases).

- **`.3dsx`** : le copier dans `/3ds/` sur la carte SD, puis le lancer depuis le Homebrew Launcher.
- **`.cia`** : le copier sur la carte SD et l'installer avec FBI. Le jeu apparaît sur le menu HOME.

Les deux versions partagent les sauvegardes (`/3ds/mindustry-3ds/`). Le son demande le firmware DSP de la console,
à extraire une fois : L + Bas + Select (menu Rosalina), « Miscellaneous options », « Dump DSP firmware ».

Testé sur une 2DS (premier modèle).

## Commandes

- **Stick** : piloter le drone. **A** (maintenir) : miner. **START** : menu principal. **SELECT** : vague suivante.
- **R** : mode construction au stylet. Glisser trace une ligne, construite quand on lève le stylet. « Blocs » ouvre
  la grille, **L** change de bloc, **Y** tourne.
- **B** (hors construction) : mode commandement. Encadrer ses unités, puis toucher le sol ou un ennemi.
- **Planète** : stylet ou stick pour tourner, croix pour changer de secteur, **L/R** pour zoomer, **A** pour lancer.
- **Schémas** : en mode construction, bouton en haut à droite, pour copier, tourner et poser une zone.
- **Processeurs** : en mode construction, les toucher pour les programmer. « Liens » relie des blocs. Les programmes
  peuvent se lire et s'écrire dans `/3ds/mindustry-3ds/logic/nom.mlog`.

## Compiler

    docker run --rm -v "$PWD":/w -w /w devkitpro/devkitarm make

Le `.cia` se fabrique ensuite avec `tools/make_cia.sh` (il faut `makerom` et `bannertool`).

Tests de la logique sur PC :

    gcc -std=gnu11 tests/test_game.c source/game.c -lm -o test_game && ./test_game

## Régénérer les fichiers dérivés du jeu

Inutile pour compiler. Avec une copie du code de Mindustry (Python 3 et Pillow) :

    python3 tools/gen_blocks.py .
    python3 tools/gen_sectors.py <dossier Mindustry> .
    python3 tools/gen_planet.py <dossier Mindustry> .
    tools/convert_music.sh <dossier Mindustry>        # avec ffmpeg
    python3 tools/gen_info.py . <dossier Mindustry>   # effets sonores et descriptions, avec ffmpeg
    python3 tools/convert.py <dossier Mindustry> . $(cat tools/sectors.txt)

`data/content-160.9.zip` contient les données extraites avec `tools/ExtractContent.java` et `server-release.jar`
(publication officielle de Mindustry). Les cartes numérotées viennent de `tools/numbered.py`.

## Licence et crédits

[GPL-3.0](LICENSE). Mindustry est créé par **Anuken** : les cartes, images, sons, musiques, textes, police et
données dérivés du jeu restent sous sa licence. Version d'origine : commit 40da004 (contenu 160.9).

Portage réalisé par Adrien Piechocki avec [Claude Code](https://claude.com/claude-code).
