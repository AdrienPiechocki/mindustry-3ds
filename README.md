# Mindustry 3DS

Portage homebrew non officiel de [Mindustry](https://github.com/Anuken/Mindustry) (Anuken) pour Nintendo 3DS / 2DS.
Licence GPL-3.0 (voir `LICENSE`) : le code, les cartes, les images, la police et les données dérivés du jeu
restent sous cette licence. Version d'origine : commit 40da004 (contenu 160.9). Sans multijoueur ni mods.

## Ce qui est jouable
- Menu principal ; Partie perso. et Éditeur ne sont pas encore faits.
- Secteurs Ground Zero, Frozen Forest, Cratered Battleground et Biomass Facility, avec leurs vagues.
- Drone, minage, construction et démolition progressives, mode build au stylet.
- Blocs : convoyeur, jonction, routeur, foreuses mécanique et pneumatique, presse à graphite, Duo,
  Scatter, Scorch, murs de cuivre petit et grand, nœud électrique, générateur à charbon, réparateur,
  pompe mécanique, tuyau, routeur et jonction à eau, générateur à vapeur, four, fonderie de silicium,
  Hail (artillerie, sol seulement) et Salvo (rafales). Le titane demande la foreuse pneumatique.
- Cinq secteurs de survie, dont Stained Mountains (300×300) avec les Fortress, Horizon et Pulsar.
- Les 28 secteurs de Serpulo sont dans la campagne (liste à faire défiler au stick), avec toutes les unités ennemies.
  Les bateaux restent sur l'eau. Les attaques se gagnent en détruisant tous les noyaux ennemis.
- Arsenal de fin de campagne : foreuse laser et thorium, murs de titane et de thorium, Arc, Lancer, Ripple, Fuse,
  usine aérienne, reconstructeurs (Dagger → Mace → Fortress, Flare → Horizon → Zenith).
- Secteurs d'attaque, par exemple Fungal Pass : détruire les deux noyaux ennemis. L'usine terrestre (silicium, plomb, courant)
  produit des Daggers qui avancent seuls ; le drone et les tourelles tirent aussi sur la base.
- L'eau accélère les foreuses et refroidit les tourelles. L'arbre de recherche défile avec le stick.
- Arbre de recherche (coûts du jeu) et sauvegarde sur la carte SD (`/3ds/mindustry-3ds/`).

Pas encore : la planète Erekir, les autres liquides que l'eau, les unités navales alliées, plastanium, phase et surge.
La foreuse laser marche sans courant, et les reconstructeurs transforment une unité à distance.
Dans les attaques, les tourelles ennemies ne manquent jamais de munitions. Sur Naval Fortress, les noyaux ennemis ne s'atteignent que par les airs.
Écarts avec le jeu : un seul noyau par carte,
les Nova ne soignent pas et les Atrax et Spiroct ne franchissent pas les murs.

## Commandes
Stick : piloter le drone. A (maintenir, hors mode build) : miner. R : mode build au stylet.
En mode build : glisser le stylet trace une ligne droite, construite quand on le lève (finir sur la barre annule).
« Blocs » ouvre la grille, L change de bloc, Y tourne.
Hors mode build, B commande tes unités : elles se regroupent là où est le drone, puis B les renvoie à l'attaque.

La campagne se choisit sur la planète Serpulo : glisser le stylet ou pousser le stick la fait tourner, la croix
passe d'un secteur à l'autre, L et R zooment, toucher deux fois un secteur (ou A) le lance.

Les deux premiers secteurs ont un tutoriel. Il se lance avec une nouvelle partie, ou à tout moment avec le bouton
« Tutoriel » de la planète (qui remplace la partie en cours sur ce secteur). Maintenir X le passe.
Il suit celui du jeu, sans l'étape des batteries (pas encore portées).
SELECT : vague suivante. START : menu principal. Hors mode build, maintenir la mini-carte : regarder ailleurs.
Réglages : « Effacer toute la sauvegarde » (deux touches) repart de zéro.

## Musique, langue et réglages
Le jeu est en anglais par défaut ; le français se choisit dans « Settings ». On y règle aussi le volume de la
musique, la difficulté (les cinq du jeu), les secteurs contestés et l'affichage des images par seconde.

La musique demande le firmware DSP de la console, à extraire une fois : L + Bas + Select (menu Rosalina),
« Miscellaneous options », « Dump DSP firmware ».

## Secteurs contestés
La base d'un secteur capturé est conservée. Pendant que tu joues ailleurs, un secteur voisin d'un territoire
ennemi peut être attaqué : il clignote en rouge sur la planète. « Défendre » y ramène avec ta base, dont le
stock est repris dans la réserve ; il faut tenir 10 à 20 vagues de plus. Noyau détruit : secteur perdu.
Les secteurs capturés avant cette version n'ont pas de base conservée et ne sont donc pas attaqués.
Écart avec le jeu : après 10 minutes de calme, 5 % de chances par tour de 2 minutes (1 % dans le jeu).

## Compiler
    docker run --rm -v "$PWD":/w -w /w devkitpro/devkitarm make

Copier ensuite `mindustry-3ds.3dsx` dans `/3ds/` sur la carte SD.

Tests de la logique sur PC :

    gcc -std=gnu11 tests/test_game.c source/game.c -lm -o test_game && ./test_game

## Régénérer les fichiers dérivés du jeu
Inutile pour compiler. Avec une copie du code de Mindustry (Python 3 et Pillow) :

    python3 tools/gen_blocks.py .
    python3 tools/gen_sectors.py <dossier Mindustry> .
    python3 tools/gen_planet.py <dossier Mindustry> .
    tools/convert_music.sh <dossier Mindustry>        # avec ffmpeg
    python3 tools/convert.py <dossier Mindustry> . $(cat tools/sectors.txt)

`data/content-160.9.zip` contient les données extraites avec `tools/ExtractContent.java` et
`server-release.jar` (publication officielle de Mindustry) :

    javac -d classes -cp server.jar tools/ExtractContent.java
    java -cp classes:server.jar ExtractContent <dossier de sortie>
