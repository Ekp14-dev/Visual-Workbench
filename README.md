# Visual Workbench

![Logo de Visual Workbench](logo.png)

**Auteur : EKP** · Mod Geode pour Geometry Dash. Visual Workbench permet de choisir un fond vidéo pour le menu principal et plusieurs écrans de navigation, de gérer la musique et de remplacer certaines textures locales. Les commandes média sont accessibles dans **Eclipse → Video / MP3** : pas de panneau séparé et pas de raccourci `O`.

> **Identité :** nom affiché `Visual Workbench`, auteur `EKP`. L’identifiant Geode reste `oshi.visual-workbench` afin de conserver le dossier de configuration et les réglages des installations existantes. Ne le modifie pas pour une simple opération de rebranding.

## Compatibilité et état des tests

- **Release publiée vérifiée :** `v0.4.1`, Geometry Dash 2.2081, Geode 5.11.2, Windows 64 bits. La validation vidéo en jeu ne couvre pas tous les codecs, résolutions ou pistes audio.
- **Préparation en cours :** deux profils distincts — GD 2.2081 / Geode 5.11.2 et GD 2.2091 / Geode 6.1.0 — pour Windows x64, macOS, iOS, Android 32 bits et Android 64 bits.
- **Premier smoke test CI :** 8 des 10 builds cible/version ont réussi (Windows, macOS, Android32 et Android64 pour les deux pistes); les tests synthétiques de packaging ont aussi réussi. Les deux builds iOS ont échoué. Pour GD 2.2091, le linker signale `FMODAudioEngine::stopMusic(int)` absent; le code utilise maintenant `stopChannel(0)`, à pousser et retester. Pour GD 2.2081, l’échec vient de `GeodeBindings/GeneratedSource.cpp` où les types FMOD ne sont pas déclarés; CMake force maintenant l’inclusion de `Geode/fmod/fmod.hpp` uniquement pour iOS/Geode 5. Ce contournement reste à pousser et retester.
- **Décodeurs présents dans le code :** Media Foundation (Windows), AVFoundation (macOS/iOS) et MediaCodec/MediaExtractor avec AImageReader (Android). Les builds CI sont des contrôles de compilation uniquement; aucun test en jeu sur appareils n’a été fait et aucune cible n’est encore déclarée validée.
- **Android :** les backends utilisant `AImageReader` demandent Android API 24 ou ultérieur.
- **Eclipse :** v1.9.4 ou version compatible — dépendance obligatoire.
- **Linux :** reporté, conformément à la portée décidée.

Une ancienne compilation Windows avait échoué au linkage sur `NodeProvidingEvent::send(CCNode*&)`; le code appelle maintenant la méthode inline héritée de `GlobalEvent`. Les deux builds Windows du premier smoke test passent, ce qui confirme cette correction. Voir [`changelog.md`](changelog.md) et [`PORTAGE-2.2091-MULTIPLATEFORME.md`](PORTAGE-2.2091-MULTIPLATEFORME.md).

## Fonctions

### Fonds vidéo des écrans

- La vidéo sélectionnée dans Eclipse est utilisée pour le menu principal et les écrans **CreatorLayer**, **Saved Levels**, **My Levels**, **Map Packs**, **Featured**, **Top Lists**, **Quick Search** et les **classements**.
- Actualiser la liste après l’ajout ou la suppression d’un fichier MP4; elle reste paginée par groupes de six.
- Répéter la vidéo sélectionnée ou, si la répétition est désactivée, passer au MP4 suivant à la fin.
- Effacer la sélection pour revenir au fond Geometry Dash normal.
- Le rendu et la teinte restent sous l’interface. L’image est mise à l’échelle uniformément pour couvrir le viewport; si son ratio diffère de celui de l’écran, les bords en excès sont centrés et rognés plutôt que l’image déformée.
- Teintes approuvées : CreatorLayer bleu `#2588FF` (12 %); Saved Levels/My Levels cyan `#26C6DA` (12 %); Map Packs, Featured, Top Lists, Quick Search et classements bleu-violet `#5B6EFF` (10 %).

### Page Mods Geode

- Le réglage Geode **Fond vidéo dans la page Mods Geode** est **désactivé par défaut**.
- Quand il est activé, il utilise le même MP4 sélectionné dans Eclipse et applique la teinte mauve `#AA73D8` à 10 %.
- Quand il est désactivé, la lecture vidéo et l’audio gérés par Visual Workbench sont arrêtés et le fond de thème Geode est restauré.

### Musique

- Sélectionner un MP3 distinct dans Eclipse et l’utiliser comme remplacement audio.
- Quand le remplacement MP3 est désactivé, le mod essaie d’utiliser la piste audio du MP4 si elle est présente et décodable.
- L’extraction audio du MP4 s’effectue en arrière-plan vers un cache WAV temporaire. Lorsque l’audio est prêt, la lecture vidéo redémarre au début afin de resynchroniser l’image et le son.
- Le lecteur audio est partagé entre les écrans pris en charge afin de ne pas interrompre la piste lors d’une transition; l’arrêt est différé brièvement pour laisser la couche suivante reprendre la lecture.
- Le cache audio temporaire est nettoyé au chargement du mod et à la fermeture du jeu.
- Le mod ne remplace ni ne modifie `Resources/menuLoop.mp3` sur le disque.

### Remplacement local de textures

- Le mod peut monter le dossier `texture-pack` avant le chargement des ressources.
- Place les PNG/PLIST sous les noms de ressources d’origine, puis redémarre Geometry Dash.
- Certains mods chargent leurs textures avec un système personnalisé qui peut contourner le pack local; le remplacement n’est donc pas garanti pour chaque ressource.

## Installation et première utilisation

1. Installe Geode pour Geometry Dash 2.2081 sur Windows.
2. Installe Eclipse v1.9.4 ou compatible. Il s’agit d’une dépendance obligatoire.
3. Construis ou récupère le paquet `.geode` de Visual Workbench et installe-le avec Geode.
4. Lance le jeu, ouvre **Eclipse → Video / MP3**, puis clique sur **Ouvrir le dossier des vidéos MP4** ou **Ouvrir le dossier de musique MP3**.
5. Copie les fichiers directement dans les dossiers ouverts. Les sous-dossiers ne sont pas parcourus.
6. Reviens dans Eclipse, clique sur **Actualiser les listes de médias**, puis choisis la ligne correspondant au nom du fichier.
7. Pour un MP3 séparé : sélectionne-le, puis active **Utiliser le MP3 sélectionné à la place du son vidéo**. Si cette option reste désactivée, le MP4 est utilisé comme source audio lorsqu’il le permet.
8. Pour afficher la vidéo sur la page Mods Geode, active **Fond vidéo dans la page Mods Geode** dans les réglages du mod. L’option est désactivée par défaut; la désactiver arrête la vidéo et l’audio du fond.

Les listes montrent six fichiers à la fois. Utilise **Page précédente/suivante** pour parcourir les autres fichiers. L’étiquette **Vidéo sélectionnée** et la ligne **État vidéo** indiquent ce qui est actif et l’état du décodage.

## Dossiers et fichiers créés

Tous les fichiers média sont stockés dans le dossier de configuration Geode du mod. L’identifiant stable détermine le chemin :

```text
<Geode config>/oshi.visual-workbench/
├── media/
│   ├── videos/       MP4 lus comme fonds des écrans pris en charge
│   ├── mp3/          MP3 sélectionnables comme remplacement audio
│   ├── audio-cache/  cache WAV temporaire extrait des MP4
│   └── menu-video-decoded-first-frame.bmp  image de diagnostic du premier rendu
└── texture-pack/     PNG/PLIST de remplacement local
```

Le BMP de diagnostic est remplacé au prochain chargement vidéo. Il sert à distinguer un problème de pixels décodés d’un problème d’affichage; il n’est pas nécessaire à la lecture et peut être supprimé. Le journal Geode consigne également les dimensions, stride, taille de texture, échelle et coordonnées de rendu.

## Formats vidéo et convertisseur fourni

Les décodeurs natifs lisent la première piste vidéo et convertissent ses images en RGBA pour le rendu Cocos : Media Foundation sur Windows, AVFoundation sur macOS/iOS, et MediaCodec avec AImageReader sur Android. Le profil recommandé sur toutes les cibles est :

- conteneur **MP4**;
- vidéo **H.264/AVC**, pixel format **YUV 4:2:0 (`yuv420p`)**;
- fréquence raisonnable; la lecture limite les mises à jour du fond à environ **30 images/s**;
- audio du MP4 en **AAC-LC**, si la source contient une piste audio.

Les codecs acceptés dépendent des capacités du système et de l’appareil. Media Foundation dépend des codecs Windows; Android dépend des décodeurs MediaCodec présents sur l’appareil. D’autres encodages MP4 peuvent fonctionner, mais ne sont pas garantis; si une vidéo refuse de démarrer, convertis-la vers le profil ci-dessus. Les profils mobiles doivent encore passer les essais CI et appareils réels avant d’être annoncés comme validés.

Le projet comprend une application de conversion locale dans [`converter/`](converter/). Elle accepte MP4, M4V, MOV, MKV, WebM et AVI. Depuis ce dossier :

```sh
npm install
npm run dev
```

Le site conserve le ratio source et propose une taille maximale de 1080p, 720p ou 480p. La sortie vidéo est H.264/AVC (`yuv420p`), plafonnée à 30 i/s; le son inclus est AAC-LC, 160 kbit/s, 44,1 kHz stéréo. L’export MP3 séparé, à 192 kbit/s, 44,1 kHz stéréo, est facultatif. Si la source n’a pas de son, seul le MP4 est créé; si l’export MP3 échoue, l’audio AAC reste dans le MP4. `npm run build` génère la version statique du site.

**Confidentialité du convertisseur :** le fichier vidéo choisi n’est pas envoyé à un serveur; FFmpeg s’exécute dans le navigateur via WebAssembly. Au premier lancement, le navigateur télécharge toutefois le moteur FFmpeg depuis jsDelivr (environ 32 Mo), donc une connexion Internet est nécessaire à ce moment-là. Les fichiers téléchargés sont à copier dans `media/videos` et, si besoin, `media/mp3`.

## Dépannage

### Aucun fichier n’apparaît dans Eclipse

- Vérifie que le fichier est directement dans `media/videos` ou `media/mp3` et possède l’extension `.mp4` ou `.mp3`.
- Clique sur **Actualiser les listes de médias**.
- Si le fichier a été déplacé après sélection, sélectionne-le à nouveau.

### Le fond vidéo ne démarre pas

- Attends quelques secondes et lis la ligne **État vidéo**.
- Vérifie le journal Geode. Le backend Windows consigne le format, la taille du buffer et le stride Media Foundation; les backends mobiles rapportent les erreurs natives. Le mod journalise aussi les dimensions de texture et les transformations Cocos.
- Essaie une conversion MP4 H.264/AVC en `yuv420p`.
- Si l’image du premier décodage est incorrecte, compare `menu-video-decoded-first-frame.bmp` avec la source. Si le BMP est correct mais l’image du jeu ne l’est pas, le souci est probablement après le décodage, dans le chemin de texture ou de rendu.

### Il n’y a pas de son

- Vérifie qu’une piste audio existe dans le MP4 et que le décodeur natif du système peut la lire.
- Pour le remplacement séparé, choisis d’abord un MP3, puis active son option dans Eclipse.
- Si l’extraction audio du MP4 échoue, convertis le son en MP3 et utilise le remplacement MP3.

### Une texture ne change pas

- Vérifie le nom et le chemin de ressource d’origine, puis redémarre le jeu.
- Certaines ressources sont chargées par des méthodes personnalisées et ne passent pas par le pack monté par le mod.

## Construire le mod

Le dépôt conserve le profil racine Windows x64 / GD 2.2081 / Geode 5.11.2. Le workflow `.github/workflows/build.yml` produit toujours l’artefact Windows historique `Visual-Workbench-Win64`.

La préparation multiplateforme utilise CMake, un compilateur C++23 et le SDK Geode de chaque piste. `.github/workflows/platform-port-smoke.yml` vérifie manuellement les dix combinaisons GD/plateforme sans publier de paquet. Après réussite de ces builds et validation en jeu, `.github/workflows/build-dual-gd-bundle.yml` peut construire les dix paquets, réunir les cinq binaires de chaque version dans deux `.geode`, puis fournir un seul artefact ZIP. Ce workflow ne crée pas de GitHub Release et ne soumet rien à l’Index Geode. Les numéros de version des deux paquets doivent être distincts et approuvés avant une vraie publication; les valeurs par défaut sont provisoires.

Pour Android, les backends utilisent `AImageReader`; les builds ciblent Android API 24 minimum. Linux n’est pas inclus.

Les tests synthétiques des scripts de packaging peuvent être lancés depuis la racine avec `python -m unittest discover -s tests`. Ils contrôlent les métadonnées et la structure des archives factices, pas la compilation ou la compatibilité en jeu.

Les en-têtes publics de l’API Eclipse v1.9.4 sont conservés dans `include/eclipse.eclipse-menu/include` comme secours pour les builds où les dépendances Geode ne les ont pas déjà mis en cache. Eclipse reste une dépendance à installer dans le jeu; la présence de ces en-têtes ne remplace pas le mod Eclipse.

Pour compiler localement le profil Windows existant avec Geode CLI :

```sh
geode build
```

Ou en utilisant CMake directement depuis la racine du dépôt :

```sh
cmake -B build
cmake --build build --config RelWithDebInfo
```

Les builds Apple/Android et Geode 6 ne sont pas encore confirmés par le workflow ni par des essais en jeu. Le script `tools/prepare_target_metadata.py` génère les métadonnées temporaires nécessaires sans modifier le profil racine. Ce dépôt ne contient pas encore de `.geode` multiplateforme validé.

## Organisation du dépôt

```text
mod.json                         métadonnées Geode et dépendance Eclipse
about.md                         description affichée dans Geode
logo.png                         icône du mod
changelog.md                     historique des versions et incidents connus
src/main.cpp                     couches Geometry Dash, audio partagé, teintes, Mods Geode et commandes Eclipse
src/compat/GeodeCompat.hpp       adaptation ciblée des chemins Geode v5/v6
src/media/DecoderInterfaces.hpp  contrat commun des décodeurs vidéo/audio
src/media/Win*Decoder.*          décodage vidéo/audio Media Foundation
src/media/AppleMediaDecoder.mm   décodage AVFoundation sur macOS/iOS
src/media/AndroidMediaDecoder.cpp décodage NDK MediaCodec/MediaExtractor sur Android
.github/workflows/               builds Windows, smoke test et bundle multi-plateforme manuel
converter/                       convertisseur vidéo local basé sur FFmpeg WebAssembly
include/eclipse.eclipse-menu/    en-têtes de secours de l’API Eclipse
```

## Licence et historique

La licence des en-têtes Eclipse utilisés comme dépendance est incluse dans `include/eclipse.eclipse-menu/LICENSE.md`; elle ne couvre pas le code principal de Visual Workbench. Aucun fichier de licence distinct pour ce code n’est fourni dans cette source, donc ne déduis pas une licence de celle des en-têtes tiers. L’auteur doit préciser les conditions de redistribution avant publication.

L’historique est écrit de façon à distinguer les faits vérifiés, les corrections confirmées en jeu et les anciens builds dont les numéros exacts n’ont pas été conservés : [`changelog.md`](changelog.md).
