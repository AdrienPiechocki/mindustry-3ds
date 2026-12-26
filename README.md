# Mindustry 3DS

Portage homebrew non officiel de [Mindustry](https://github.com/Anuken/Mindustry) (Anuken) pour Nintendo 3DS / 2DS.
Licence GPL-3.0 (voir `LICENSE`) : le code, les cartes, les images, la police et les données dérivés du jeu
restent sous cette licence. Version d'origine : commit 40da004 (contenu 160.9). Sans multijoueur ni mods.

## Ce qui est jouable
- Menu principal. Les parties personnalisées et l'éditeur de cartes ne seront pas portés.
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

La foreuse laser marche sans courant, et les reconstructeurs transforment une unité à distance.
Sur Naval Fortress, les noyaux ennemis ne s'atteignent que par les airs.
Écarts avec le jeu : un seul noyau par carte, les Nova ne soignent pas et les ennemis ne se noient pas en eau profonde.

## Erekir : les scripts des cartes

Comme dans le jeu, Onset, Aegis, Basin, Marsh, Peaks, Stronghold et Siege commencent sur une partie de la carte,
qui s'agrandit avec les objectifs. Les usines ennemies (fabricateurs, refabricateurs, assembleurs) produisent des
unités, certaines seulement à partir d'un objectif ou d'une minute donnée. Les secteurs d'attaque n'ont plus de
vagues chronométrées ; les frappes et arrivées scénarisées (Onset, Intersect, Basin, Origin) sont reprises.

Écart : la frappe nucléaire de Basin épargne le noyau (le portage n'a pas de noyaux de secours).

## Fidélité au jeu d'origine

- Chaque planète a sa propre réserve.
- Les foreuses laser et à souffle consomment de l'électricité.
- Wave et Tsunami mouillent, gèlent, goudronnent ou brûlent, et laissent des flaques.
- Les convoyeurs au plastanium transportent des paquets de dix.
- Les foreuses murales d'Erekir s'orientent à la pose (bouton de rotation).
- Scathe tire des missiles guidés, que les tourelles ennemies peuvent abattre.
- Les noyaux améliorés prennent leur vraie taille (le Bastion fait 4×4).
- Les assembleurs se nourrissent d'unités (amenées dessus) et de grands murs (livrés par convoyeur de charges).

## Blocs, brouillard, météo et sons

- Générateur thermique (sur la roche chaude), diode et radar.
- Les unités au sol se noient dans l'eau profonde, le goudron et la scorie.
- Erekir : brouillard de guerre, que le radar, les unités et les tourelles dissipent.
- Serpulo : pluie, neige, tempêtes de sable et de spores, brume, avec leurs effets.
- Sons continus des machines et de la météo.

## Schémas

En mode construction, bouton **Schémas** (en haut à droite) : copier une zone (encadrer au stylet), la tourner
(bouton ou Y) et la poser. Six emplacements, gardés sur la carte SD, programmes des processeurs compris.

## Logique

Blocs message, interrupteur, micro/logique/hyper processeur, cellule et banque mémoire, écrans logiques.
Les processeurs exécutent le **mlog** du jeu (toutes les instructions hors processeur mondial).

- En mode construction, toucher un processeur ouvre l'éditeur ; le jeu est en pause pendant ce temps.
- **Ajouter** insère une instruction, **Écrire** (ou toucher la ligne deux fois) ouvre le clavier.
- **Liens** : toucher les blocs à relier (le cercle montre la portée).
- **Ouvrir / Garder** : les programmes sont des fichiers `logic/nom.mlog` dans le dossier de sauvegarde. Tu peux
  y déposer par FTP un programme copié depuis le jeu ou le web.
- Toucher un message, une mémoire ou un écran montre son contenu ; un interrupteur bascule.

Absents : l'écran en tuiles et les toiles (canvas).

## Capacités des unités

Comme dans le jeu, pour tes unités et celles de l'ennemi :

- Nova, Poly et Oct soignent autour d'eux ; Pulsar, Bryde et Scepter rechargent des boucliers.
- Quasar et Oct portent une bulle qui arrête les tirs, Tecta un arc devant lui.
- Oxynoe accélère ses voisins ; Aegires frappe et soigne tout autour.
- Navanax, Quell et Disrupt empêchent les bâtiments de se réparer.
- Oxynoe, Cleroi et Aegires abattent les tirs et les missiles.
- Vela, Retusa et Cyerce réparent au rayon.
- Les bombes et obus ont des dégâts de zone ; Mace, Atrax, les araignées et Navanax laissent brûlure,
  fonte, sève ou électrification.

En mode commandement, des boutons apparaissent selon la sélection :

- **Voler** : Nova, Pulsar, Quasar et Vela passent par-dessus le terrain (sans tirer).
- **Charger / Poser** : Mega, Quad, Oct, Quell et Disrupt soulèvent l'unité ou le bloc sous eux (avec
  son contenu) et le reposent ailleurs.

## Logistique ennemie
Les bases ennemies vivent de leurs convoyeurs, conduits et lignes électriques (`tools/supply.py`). Coupe les
générateurs ou les nœuds : les tourelles électriques, les usines, les réparateurs et les boucliers s'arrêtent (point
jaune sur une tourelle). Coupe les convoyeurs ou les foreuses : les tourelles vident leur chargeur puis se taisent
(point rouge). Comme dans le jeu, les noyaux ennemis ne manquent jamais de rien.
Écart : le réseau est déduit de la carte (liaisons des nœuds et des ponts par portée), pas relu lien par lien ;
ce qui n'est pas explicable au départ reste alimenté.

## Règles reprises du jeu
- Vagues : Gardiens (entourés en rouge, avec leur barre de vie) et ennemis renforcés, sortis des points prévus par la carte.
- 8 unités de chaque type au maximum.
- Duo : cuivre, graphite (plus loin) ou silicium (suit sa cible). Scatter : plomb, ferraille ou verre métallisé.
  Salvo : cuivre, graphite, silicium ou thorium. La pyratite n'existe pas encore.
- Les tourelles pivotent avant de tirer et dispersent leurs tirs.
- Les ennemis visent d'abord les unités, puis les blocs les plus importants ; un mur sur la route du tir l'arrête.
  Les convoyeurs ne les bloquent pas, les Atrax et Spiroct enjambent les murs, et les Flare et Horizon
  cherchent les générateurs et les usines.

## Bases ennemies (secteurs d'attaque)
- Les usines produisent les unités prévues par la carte, après 2 minutes (7 min 30 sur Littoral Shipyard), et les font
  passer par leurs reconstructeurs. Détruire un reconstructeur les fait sortir moins évoluées.
- Les réparateurs soignent la base, les tourelles de réparation soignent les unités.
- Les boucliers arrêtent tes projectiles (pas les lasers, l'Arc, le Fuse ni les flammes) jusqu'à saturation :
  il faut plusieurs tourelles ou de gros calibres pour les faire tomber.

## Commandes
Stick : piloter le drone. A (maintenir, hors mode build) : miner. R : mode build au stylet.
En mode build : glisser le stylet trace une ligne droite, construite quand on le lève (finir sur la barre annule).
« Blocs » ouvre la grille, L change de bloc, Y tourne.
Hors mode build, B ouvre le mode commandement (carte sur l'écran du bas) : encadre tes unités au stylet (ou
touche-les une à une), puis touche le sol pour les y envoyer, ou un ennemi pour l'attaquer. « Toutes » les
sélectionne, « Libres » les rend à leur comportement normal, le stick déplace la vue, B ou « Retour » ferme.

La campagne se choisit sur la planète Serpulo : glisser le stylet ou pousser le stick la fait tourner, la croix
passe d'un secteur à l'autre, L et R zooment, toucher deux fois un secteur (ou A) le lance.

Les deux premiers secteurs ont un tutoriel. Il se lance avec une nouvelle partie, ou à tout moment avec le bouton
« Tutoriel » de la planète (qui remplace la partie en cours sur ce secteur). Maintenir X le passe.
Il suit celui du jeu, sans l'étape des batteries (pas encore portées).
SELECT : vague suivante. START : menu principal. Hors mode build, maintenir la mini-carte : regarder ailleurs.
Réglages : « Effacer toute la sauvegarde » (deux touches) repart de zéro.

## Logistique, stockage et courant
- Convoyeur en titane (plus rapide ; le tirer sur du cuivre l'améliore), pont et pont à eau : un tracé les pose
  tous les 4 cases et les relie ; on peut aussi toucher un pont puis en poser un autre aligné.
- Répartiteur, trieurs, portes de trop-plein et de sous-plein, déchargeur (depuis le noyau ou un stockage).
  En mode build, toucher un trieur ou un déchargeur choisit son objet ; toucher un conteneur montre son contenu.
- Conteneur, coffre-fort, batteries, grand nœud électrique, panneau solaire.

Confort :

- Hors du mode build, l'écran du bas montre le bloc survolé par le drone (vie, contenu, liquide ; « ? » ouvre sa fiche). La palette de blocs n'est que dans le mode build.
- L'arbre de recherche se déplace au stylet (glisser) ; un appui bref choisit un bloc.

Écarts : un conteneur collé au noyau n'agrandit pas sa capacité, et le pont garde un peu moins d'objets en route.

## Tourelles, défenses et matériaux avancés
- Tourelles : Vague, Tsunami, Parallaxe, Segment, Essaim, Cyclone, Spectre, Fusion et Présage.
- Défenses : portes (les toucher en mode build), murs de ferraille, plastanium, superchargés et phasés, mine à arcs.
- Projecteurs : soin, accélérateur et dôme, champ de force ; point et tourelle de réparation.
- Matériaux : extracteur de pétrole, compresseur à plastanium, fonderie d'alliage, tisseuse de phase.
  Le pétrole vient d'une pompe posée sur du goudron ou d'un extracteur posé sur du sable.

Écarts : Vague et Tsunami ne font que repousser (ni ralentissement ni flaques) ; l'extracteur rend selon le sable couvert.

## Industrie, liquides et réacteurs
- Pyratite, composé explosif, spores, cryofluide et scories, avec leurs usines, le séparateur et le désassembleur.
- Pompes rotative et à impulsions, extracteur d'eau, réservoirs, conduits à impulsions, blindé et phasé.
- Foreuse à souffle, convoyeur blindé, pont phasé, incinérateur, tour à surtension.
- Générateurs différentiel et RTG, réacteur au thorium (il explose sans cryofluide), réacteur à impact.
- Les tourelles acceptent la pyratite et le composé explosif ; le cryofluide les refroidit mieux que l'eau.

Écarts : la foreuse à souffle n'a pas besoin de courant ; le convoyeur blindé accepte les côtés ; le cultivateur et
l'extracteur d'eau rendent pareil partout. Restent à faire : convoyeur au plastanium, catapulte à masse, générateur
thermique, diode, logique.

## Unités
- Les 35 unités de Serpulo peuvent être produites : usines terrestre, aérienne et navale, puis les quatre
  reconstructeurs. Les deux derniers demandent du cryofluide.
- Dans une usine, toucher le bâtiment (en mode construction) pour choisir l'unité.
- Le mono mine le cuivre et le plomb ; nova, pulsar, quasar, poly, méga et oct réparent les bâtiments ;
  le poly aide aussi à construire. La touche de regroupement les fait suivre comme les autres.

Comme dans le jeu, un reconstructeur n'améliore que l'unité posée dessus : envoie-la avec le mode commandement,
ou colle une usine contre lui pour qu'elle y passe directement. Les bateaux contournent la côte.

Écarts : pas de capacités spéciales (boucliers, bombes, transport) ; toutes les unités sont disponibles dès que leur usine est recherchée.

## Secteurs numérotés
69 secteurs en plus des 29 nommés : les 46 secteurs d'attaque dont le jeu contient la carte, et 23 secteurs de
survie générés par le serveur officiel v160.9 (`tools/numbered.py`, `tools/Gen.java`). Un secteur numéroté s'ouvre
quand on a capturé le secteur nommé le plus proche. Les cartes sont compressées dans le romfs.

```sh
python3 -I tools/numbered.py <Mindustry> <server-release.jar> . <dossier de travail>
```

## Production et transferts entre secteurs
- Un secteur capturé continue de produire : ce qui arrivait au noyau à la capture (par minute) s'ajoute à la
  réserve de campagne à chaque tour, sauf s'il est attaqué.
- Rampe de lancement (envoie 100 objets dans la réserve) et aire d'atterrissage (les fait revenir).
- Noyaux Fondation et Épicentre, posés sur le noyau : plus de stockage, de santé et d'unités.
- Catapulte électromagnétique, convoyeur au plastanium, accélérateur interplanétaire.

Écarts : la réserve est commune à toute la campagne ; le noyau amélioré garde son emprise de 3×3 ;
le convoyeur au plastanium est un convoyeur rapide, sans paquets.

## Objectifs des secteurs
`tools/gen_objectives.py` reprend les objectifs inscrits dans les cartes (textes du jeu, GPL-3.0), affichés en haut
de l'écran ; X maintenu les masque. Les deux premiers secteurs gardent le tutoriel du port.

Écarts : les comptes à rebours d'événements ennemis que le port ne joue pas ne sont pas affichés ; les objectifs
impossibles ici (mode commandement, par exemple) sont considérés comme faits.

## Erekir (première tranche)
Secteur Onset (bouton « Erekir » ou Y sur l'écran des planètes) : béryllium et tungstène, foreuse à plasma, broyeur
de falaise, condenseur sur évents, transmetteur à faisceau, conduits, murs en béryllium, tourelle Brèche, four à arc,
fabricateur de chars (Stell), Bastion.

Deuxième tranche : secteur Aegis (après Onset), conduit renforcé, condenseur d'évent (eau), foreuse à impact
(tungstène), murs en tungstène, tourelle Diffuseur, fabricateur de vaisseaux (Elude).

Troisième tranche : secteur Lake (après Aegis), un lac de lave que seules les Elude peuvent survoler. La base
déjà construite à l'arrivée sur Aegis et Lake fonctionne.

Quatrième tranche : secteur Intersect (après Lake), fabricateur de robots (Merui, dont les pattes franchissent les
murs), unité volante Avert dans les vagues. Les gaz (ozone, hydrogène) ne viennent qu'aux secteurs suivants.

Cinquième tranche : secteur Atlas, électrolyseur (hydrogène à partir d'eau ; l'ozone n'est pas produit),
refabricateurs de chars (Stell → Locus) et de robots (Merui → Cleroi).

Sixième tranche : secteurs Basin et Marsh, et le Sublimateur chez l'ennemi (flamme continue). Les sprites
tiennent désormais dans deux textures.

Septième tranche : secteurs Peaks et Caldera. Le refabricateur de vaisseaux (Elude → Avert, volante) sert à gagner Peaks ; la Disperse antiaérienne apparaît chez l'ennemi.

Huitième tranche : secteurs Stronghold, Siege et Crossroads, avec Afflict, Titan, Scathe et Smite chez l'ennemi.

Neuvième tranche : ozone, cyanogène, azote et arkycite ; pompe renforcée ; chauffages, conducteurs et routeur
de chaleur ; chambre d'oxydation, creusets à carbure et à surtension, synthétiseurs de phase et de cyanogène,
concentrateur atmosphérique. La chaleur passe au contact, sans orientation, et se partage entre ce qu'elle
atteint. L'électrolyseur donne l'ozone par la gauche et l'hydrogène ailleurs. L'oxyde se fabrique, donc le
refabricateur de vaisseaux coûte à nouveau de l'oxyde.

Dixième tranche : toutes les tourelles d'Erekir se construisent (Sublimate, Titan, Disperse, Afflict, Lustre,
Scathe, Smite, Malign). La Breach et la Diffuse construites par le joueur ne tiraient pas : corrigé. Les
boosts optionnels ne sont pas portés, et les missiles de la Scathe sont des obus.

Onzième tranche : les unités restantes (Precept à Collaris), le refabricateur primaire, les trois assembleurs et
leur module, et les secteurs Ravine, Crevice, Karst et Origin. Les assembleurs prennent les matières de ce
qu'on leur livrerait (unités et murs), faute de transport de charges ; les unités lourdes demandent un module
collé à l'assembleur.

Douzième tranche : porte blindée, murs à surtension renforcés, à bouclier (sans le bouclier) et de carbure ;
jonction, pont, routeur et réservoirs renforcés ; conduit blindé, convoyeur et routeur à surtension,
sous-déversoir ; conteneur, coffre et déchargeur d'Erekir ; incinérateur à scories.

Treizième tranche : grande foreuse à plasma, foreuse à éruption, grand broyeur de falaise (tous à l'hydrogène),
chambre de combustion, générateur à pyrolyse, réacteur à flux (à chauffer) et réacteur néoplasique (le néoplasme
qu'il rejette disparaît).

Quatorzième tranche : tour et liaison à faisceau, tour de réparation, projecteur régénérant (sans le bonus au
tissu phasé), tour de construction, tour à onde de choc, noyaux citadelle et acropole. Le radar, les messages et
les toiles ne sont pas portés (le portage n'a ni brouillard ni texte libre).

Quinzième tranche : le transport de charges. Constructeurs (murs et stockages), convoyeur, routeur et catapultes
de charges, chargeur, déchargeur et déconstructeurs, secteur Split, chargeur de fret et point de déchargement (les objets
passent sans drone visible).

Mode test (dans les réglages) : tous les secteurs et blocs ouverts, noyau plein et indestructible, construction
instantanée, sans tutoriel. Ses sauvegardes sont à part (dossier `test/`) : la vraie campagne n'est pas touchée.

Écarts : la foreuse et le broyeur choisissent seuls leur côté ; pas de vagues scénarisées ni d'extension de zone ;
la zone jouable englobe d'emblée les bases ennemies ; la réserve de recherche reste commune aux deux planètes.

## Fiches des blocs
Toucher le nom du bloc choisi (le « ? » en haut à droite du menu) affiche sa fiche sur l'écran du haut, le jeu
en pause : description du jeu, vie, taille, coût, portée, munitions, recettes, courant. Dans l'arbre
technologique, c'est le bouton « ? » ou X. Les chiffres sont ceux du portage ; les descriptions sont celles du jeu
et peuvent citer des fonctions absentes (boost au silicium du réparateur, par exemple).

## Effets sonores
Tirs, pose et démolition, explosions, vagues, boucliers et boutons, avec leur volume dans les réglages.
Un son s'atténue et passe à gauche ou à droite selon sa place par rapport à la vue. Les bruits continus du jeu
(foreuses, convoyeurs, vent) et les pas des unités ne sont pas repris.

## Musique, langue et réglages
Le jeu est en anglais par défaut ; le français se choisit dans « Settings ». On y règle aussi le volume de la
musique, la difficulté (les cinq du jeu), les secteurs contestés et l'affichage des images par seconde.

Le son demande le firmware DSP de la console, à extraire une fois : L + Bas + Select (menu Rosalina),
« Miscellaneous options », « Dump DSP firmware ».

## Secteurs contestés
La base d'un secteur capturé est conservée. Pendant que tu joues ailleurs, un secteur voisin d'un territoire
ennemi peut être attaqué : il clignote en rouge sur la planète. « Défendre » y ramène avec ta base, dont le
stock est repris dans la réserve ; il faut tenir 10 à 20 vagues de plus. Noyau détruit : secteur perdu.
Les secteurs capturés avant cette version n'ont pas de base conservée et ne sont donc pas attaqués.
Comme dans le jeu : après 20 minutes de calme, 1 % de chances environ par tour de 2 minutes. C'est donc rare.
Écart avec le jeu : les secteurs ennemis « voisins » sont ici les secteurs nommés proches, faute de secteurs numérotés.

## Compiler
    docker run --rm -v "$PWD":/w -w /w devkitpro/devkitarm make

Copier ensuite `mindustry-3ds.3dsx` dans `/3ds/` sur la carte SD.

Tests de la logique sur PC :

    gcc -std=gnu11 tests/test_game.c source/game.c -lm -o test_game && ./test_game

## Paquet .cia (menu HOME)

Après `make`, `tools/make_cia.sh` fabrique `mindustry-3ds.cia` (il faut `makerom` et `bannertool`). Copie-le sur
la carte SD et installe-le avec FBI. Les sauvegardes sont celles de la version `.3dsx`
(`3ds/mindustry-3ds/`).

## Régénérer les fichiers dérivés du jeu
Inutile pour compiler. Avec une copie du code de Mindustry (Python 3 et Pillow) :

    python3 tools/gen_blocks.py .
    python3 tools/gen_sectors.py <dossier Mindustry> .
    python3 tools/gen_planet.py <dossier Mindustry> .
    tools/convert_music.sh <dossier Mindustry>        # avec ffmpeg
    python3 tools/gen_info.py . <dossier Mindustry>   # effets sonores et descriptions, avec ffmpeg
    python3 tools/convert.py <dossier Mindustry> . $(cat tools/sectors.txt)

`data/content-160.9.zip` contient les données extraites avec `tools/ExtractContent.java` et
`server-release.jar` (publication officielle de Mindustry) :

    javac -d classes -cp server.jar tools/ExtractContent.java
    java -cp classes:server.jar ExtractContent <dossier de sortie>
