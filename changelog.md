# Changelog — Visual Workbench

Ce journal distingue les changements vérifiés des essais qui n’ont pas fonctionné. Les premières versions du projet n’ont pas été conservées sous forme de tags ni d’archives numérotées; je ne leur attribue donc pas de faux numéros de version. L’historique pré-0.4.0 ci-dessous est reconstitué à partir du code, des archives disponibles et des tests rapportés.

## Portage multi-plateforme — non versionné, préparation en cours

Les modifications ci-dessous préparent les profils GD 2.2081/Geode 5.11.2 et GD 2.2091/Geode 6.1.0 pour Windows x64, macOS, iOS, Android32 et Android64. Le premier smoke run CI a passé 8 builds sur 10 (Windows, macOS et Android pour les deux pistes); les deux builds iOS ont échoué. Les deux causes sont maintenant identifiées et les contournements sont dans le workspace, mais ils attendent un nouveau run CI. Il ne s’agit pas encore d’une release compatible, et les backends mobiles doivent encore être testés sur appareils réels.

- Ajout d’une interface commune `VideoDecoder` / `AudioDecoder` et d’une fabrique par plateforme.
- Ajout des backends AVFoundation macOS/iOS et Android NDK MediaCodec/MediaExtractor/AImageReader, en plus de Media Foundation Windows. Android est configuré avec Android API 24 minimum.
- Ajout d’un adaptateur de chemins Geode v5/v6 et d’un générateur de métadonnées CI qui laisse intact le `mod.json` publié à la racine.
- Ajout d’un workflow manuel de compilation des dix cibles et d’un pipeline prévu pour combiner cinq binaires par version de GD puis livrer un ZIP unique; Android est explicitement ciblé sur API 24 minimum.
- Adaptation de l’appel `FMODAudioEngine::playMusic` à la différence `gd::string` (Geode 5) / `std::string` (Geode 6).
- Après le premier smoke run, remplacement de `FMODAudioEngine::stopMusic(0)` par `stopChannel(0)` pour éviter le symbole absent du binding iOS GD 2.2091; le correctif local attend un nouveau build CI.
- Ajout d’un contournement CMake iOS/Geode 5 qui pré-inclut `Geode/fmod/fmod.hpp` pour la cible `GeodeBindings`, dont `GeneratedSource.cpp` utilisait des types FMOD non déclarés sur GD 2.2081; ce changement doit aussi être confirmé par CI.
- Ajout de limites de dimensions vidéo et d’erreurs explicites quand une piste vidéo ne produit aucune image; ces garde-fous ne remplacent pas les essais sur appareils.
- Durcissement du contrôle de package : les noms complets `.dylib` et `.ios.dylib` sont vérifiés séparément afin qu’un binaire iOS ne masque pas l’absence du binaire macOS.
- Ajout de tests synthétiques de packaging, y compris le cas de régression macOS/iOS; aucun `.geode` universel ni ZIP de release réel n’a été produit.
- Linux est reporté. La publication sur l’Index Geode reste distincte et n’est pas déclenchée par ces workflows.

## Extension des fonds vidéo — non versionnée, en cours

Cette extension est ajoutée au dossier de travail après les livrables v0.4.1; les archives v0.4.1 et son patch restent inchangés.

- Ajout des hooks pour CreatorLayer, LevelBrowserLayer (Saved Levels, My Levels, Map Packs, Featured et Top Lists), LevelSearchLayer (Quick Search) et LeaderboardsLayer.
- Ajout des quatre teintes approuvées, appliquées au-dessus de la vidéo et sous l’interface : bleu `#2588FF`/12 %, cyan `#26C6DA`/12 %, bleu-violet `#5B6EFF`/10 % et mauve `#AA73D8`/10 %.
- Intégration de la page Mods Geode via `NodeProvidingEvent`; le réglage `geode-mod-background` est désactivé par défaut et restaure le fond Geode natif, tout en arrêtant le lecteur et l’audio de Visual Workbench lorsqu’il est désactivé.
- Correction après le premier build Windows : `NodeProvidingEvent::send(CCNode*&)` causait un symbole non résolu au linkage. La demande du fond est maintenant dispatchée par la méthode inline de la base `GlobalEvent`, après résolution explicite du thème actif; il faut relancer le build pour confirmer la correction.
- Déplacement de la lecture audio vers un service partagé et conservation du lecteur pendant les transitions entre couches prises en charge.
- La sélection vidéo reste celle déjà enregistrée par Eclipse (`selected-video`); aucun nom de MP4 n’est codé en dur.
- **Validation restante :** le SDK Geode n’est pas installé dans cet environnement (`GEODE_SDK` absent). La correction du symbole a depuis passé les builds Windows du premier smoke test. Les hooks, l’ordre d’affichage et la continuité audio restent à tester en jeu sur Geometry Dash 2.2081/Geode 5.11.2.

## 0.4.1 — Rebranding et documentation — release publiée

La release `V0.4.1` a été publiée; cette entrée décrit la portée de cette version, sans inclure les changements multi-plateformes non versionnés ci-dessus.

- Nom affiché ramené à **Visual Workbench**; auteur défini comme **EKP**.
- Ajout d’un logo Geode illustrant le fond vidéo et les outils média.
- Réécriture du README et de la description Geode : compatibilité, usage, dossiers, formats, compilation, dépannage et état réel des tests.
- Ajout de ce changelog complet et transparent.
- Harmonisation des noms visibles du projet et du convertisseur, sans changer l’identifiant Geode `oshi.visual-workbench` afin de préserver les réglages et dossiers déjà installés.
- Aucun nouveau comportement vidéo ou audio n’est revendiqué dans cette révision.

## 0.4.0 — Rendu vidéo vérifié en jeu

### Ajouts et corrections

- Commandes MP4/MP3 intégrées à l’onglet Eclipse **Video / MP3** : aucune fenêtre média séparée et aucun raccourci `O`.
- Parcours paginé des MP4 et MP3, actualisation des listes, ouverture des dossiers, sélection, répétition vidéo, passage au MP4 suivant et retour au fond Geometry Dash normal.
- Option de remplacement de la piste audio du MP4 par un MP3 sélectionné.
- Lecture vidéo Media Foundation avec conversion de la première piste vidéo vers RGB32; extraction audio en tâche de fond vers un cache WAV temporaire.
- Rendu de la vidéo derrière les éléments interactifs du menu.
- Correction du cadrage à partir de la taille réelle du sprite Cocos et des coordonnées du viewport visible, plutôt qu’en supposant que les pixels décodés et les unités de rendu sont identiques.
- Maintien de l’orientation verticale qui avait été confirmée correcte avant la correction de cadrage.
- Ajout de journaux de diagnostic et d’une image BMP du premier frame décodé pour aider à séparer les erreurs de décodage de celles de rendu.

### Problèmes rencontrés — et résultat réel

- Le MP4 source reçu, `ai-hoshino-bw-purple-edges-preview.mp4`, apparaissait correctement cadré lorsqu’il était lu hors du jeu (1280 × 720, environ 3,5 secondes). Le fichier source n’était donc pas considéré fautif.
- Le premier calcul d’échelle avec `max(sx, sy)` n’a pas corrigé le problème; passer à une échelle basée sur la largeur n’a pas changé le résultat non plus.
- La couche vidéo a ensuite reçu une taille explicite ainsi qu’une ancre et une position à l’origine. Les captures suivantes montraient toujours un visage petit en bas à gauche, parfois coupé par le bas, avec des pixels/artefacts ailleurs. Ce correctif n’a pas été présenté comme une réussite.
- Les comparaisons automatiques de pixels entre captures et MP4 étaient instables et n’ont pas fourni de décalage fiable. Elles n’ont pas servi de preuve d’un correctif.
- Un autre fichier vidéo candidat, `0a9ee089c07bd6ccf6555a3f2ee2f3bc_720w.mp4`, a été explicitement écarté par le mainteneur; il ne doit pas être confondu avec le clip testé.
- Le dernier ajustement a calculé l’échelle depuis la géométrie effective du sprite, converti les coins visibles du jeu dans l’espace local de la couche et journalisé les dimensions de texture et les transformations. Le mainteneur a indiqué que la compilation était réussie, puis a fourni une capture en jeu et confirmé que « ça marche » : le contenu vidéo remplit désormais l’écran.
- Les journaux détaillés et le BMP de diagnostic n’ont pas été nécessaires pour confirmer visuellement ce résultat; la cause exacte n’a donc pas été isolée par une lecture de ces diagnostics. La vérification positive porte sur le rendu montré dans la capture, pas sur tous les codecs et toutes les résolutions.

### Limites qui restent à connaître

- Le test visuel confirmé porte sur un clip de menu; il ne prouve pas le fonctionnement de chaque variante MP4, chaque codec Windows, chaque résolution, ni toutes les pistes audio.
- Media Foundation doit pouvoir décoder le flux. H.264/AVC en `yuv420p` reste le format recommandé.
- La gestion du son intégré et du remplacement MP3 n’a pas reçu, dans cet historique, la même vérification visuelle/audio que le cadrage.
- Les remplacements de textures peuvent échouer pour les ressources chargées par des systèmes personnalisés d’autres mods.

## Historique antérieur à 0.4.0 — versions exactes non archivées

- Le projet a commencé sous le nom **Oshi Visual Workbench**. Ce nom et le crédit **Oshi No Ko** ont été remplacés dans la révision 0.4.1 à la demande du mainteneur; l’identifiant Geode historique est conservé.
- Les commandes média ont été consolidées dans Eclipse. La décision retenue est explicite : pas de panneau séparé, pas de touche `O`.
- Des ajustements CMake et l’ajout des en-têtes publics Eclipse comme secours local ont été nécessaires pour rendre les builds plus reproductibles. Dans l’environnement de travail de l’assistant, le SDK Geode n’était pas installé; les compilations locales y échouaient faute de ses en-têtes. Ce n’était pas une preuve que le build Windows du mainteneur échouait.
- Media Foundation refusait initialement certaines conversions de pixels. L’activation de `MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING` a été ajoutée avant la demande de sortie RGB32.
- L’orientation a été ajustée séparément avec `setFlipY(true)` et a ensuite été signalée correcte; elle n’a pas été annulée pendant le travail sur le cadrage.
- Plusieurs corrections de taille et de position ont échoué avant que la géométrie réelle de la texture, du sprite et du viewport soit prise en compte. Les captures de visage minuscule/décalé et d’artefacts ont été conservées comme symptômes, pas maquillées en succès.
