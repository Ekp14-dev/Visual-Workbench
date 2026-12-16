# Portage Geode 6 / GD 2.2091 et multi-plateforme

## Portée retenue

- Préserver la release publiée `V0.4.1` et le profil racine Windows / GD 2.2081 / Geode 5.11.2.
- Préparer deux pistes indépendantes : GD 2.2081 avec Geode 5.11.2, et GD 2.2091 avec Geode 6.1.0.
- Cibles prévues pour chacune : Windows x64, macOS, iOS, Android 32 bits et Android 64 bits.
- Les fonctions vidéo et audio restent dans le périmètre, y compris sur mobile. Les MP3 séparés passent par FMOD; les pistes audio de MP4 sont extraites vers un cache WAV.
- Linux est reporté.
- Livraison finale prévue : un seul ZIP pratique, contenant deux `.geode` universels distincts (un par version de GD). Chaque package gardera son lien direct séparé pour une future soumission Geode Index.

## Changements déjà préparés dans le code

- `release-targets.json` fixe les versions Geode/GD, les cibles et Android API 24 minimum pour les backends NDK utilisés.
- `tools/prepare_target_metadata.py` génère un `mod.json` par piste dans le checkout éphémère CI; le `mod.json` racine et la release existante ne sont pas écrasés par le script.
- `src/compat/GeodeCompat.hpp` centralise les différences de chemins v5 (`std::filesystem`) et v6 (`asp::fs`); `main.cpp` adapte `FMODAudioEngine::playMusic` entre `gd::string` et `std::string`, puis arrête le canal via `stopChannel(0)` pour éviter le binding iOS manquant de `stopMusic(int)` en Geode 6.
- `CMakeLists.txt` pré-inclut `Geode/fmod/fmod.hpp` dans la cible `GeodeBindings` uniquement pour iOS/Geode 5, afin de contourner l’absence de déclarations FMOD dans le code généré pour GD 2.2081. Ces deux corrections iOS restent à confirmer par un nouveau build.
- `src/media/DecoderInterfaces.hpp` isole le renderer de ses backends; `MediaDecoderFactory.cpp` sélectionne Media Foundation sur Windows, AVFoundation sur macOS/iOS et le NDK MediaCodec/MediaExtractor avec AImageReader sur Android.
- `AppleMediaDecoder.mm` lit les images BGRA via AVAssetReader et extrait l’audio PCM; `AndroidMediaDecoder.cpp` utilise MediaCodec/MediaExtractor et convertit les plans YUV d’AImageReader en RGBA.
- `.github/workflows/platform-port-smoke.yml` propose dix compilations manuelles (2 versions GD × 5 cibles); c’est un contrôle de compilation, pas un test d’exécution.
- `.github/workflows/build-dual-gd-bundle.yml` est le pipeline manuel prévu pour construire les dix `.geode` plateforme, combiner les cinq binaires de chaque piste et fournir un seul artifact ZIP. Il ne crée ni GitHub Release ni soumission d’index.
- `tools/combine_platform_geodes.py`, `tools/package_dual_gd_release.py` et `tools/stage_geode.py` valident et assemblent ces artefacts; le package final vérifie les noms exacts des binaires macOS et iOS.

## État de validation — ne pas publier comme compatible avant CI et essais

La première exécution de `platform-port-smoke.yml` a fait passer les tests de packaging ainsi que **8 builds cible/version sur 10** : Windows, macOS, Android32 et Android64 pour les deux pistes. Les deux builds iOS ont échoué. Pour GD 2.2091, le linker signale `FMODAudioEngine::stopMusic(int)` absent pour iOS; le workspace appelle maintenant `stopChannel(0)`, disponible dans les bindings iOS des deux pistes, mais cette correction n’a pas encore été poussée ni retestée. Pour GD 2.2081, l’échec se produit dans la cible Geode `GeodeBindings` : `GeneratedSource.cpp` utilise les types FMOD sans inclure leurs déclarations. CMake force maintenant `Geode/fmod/fmod.hpp` dans cette cible, uniquement pour iOS/Geode 5; cette solution de contournement doit encore être poussée et retestée. Ces builds ne sont que des contrôles compile/link : aucun test en jeu macOS, iOS ou Android n’a été fait. Android demande API 24 ou ultérieur. La compatibilité runtime, les hooks, les dépendances Eclipse et les chemins sandboxés restent à vérifier. Le package publié `V0.4.1` demeure Windows / GD 2.2081 uniquement.

Le build local n’est pas possible dans le workspace courant : `GEODE_SDK` et le NDK Android sont absents, et le code Objective-C++ Apple ne peut pas être compilé sur l’hôte Linux. Le test C++ de l’implémentation Android utilise les en-têtes NDK et passe en syntaxe seule; cela ne remplace pas le build par l’action Geode ni les tests sur appareils.

## Étapes nécessaires avant un ZIP de release

1. Pousser les deux correctifs iOS — `stopMusic(0)` → `stopChannel(0)` et l’option CMake de pré-inclusion FMOD pour Geode 5 — puis relancer `platform-port-smoke.yml`. Si GD 2.2081/iOS échoue encore, relever le premier bloc `FAILED:` complet; ne passer au bundle que lorsque les dix builds réussissent.
2. Si les dix compilations passent, lancer le pipeline de bundle sur une branche de test; vérifier qu’il produit exactement deux `.geode` universels et un ZIP valide.
3. Installer les builds sur Geometry Dash 2.2081 et 2.2091 : tester Windows, macOS, iOS, Android32 et Android64 séparément, ainsi que chaque architecture sur un appareil réel compatible.
4. Vérifier les MP4 H.264/AAC, les fichiers MP3, la boucle/arrêt, la synchronisation audio, les transitions d’écrans, les chemins de médias, le fallback, les teintes, les réglages Geode et l’accès aux dossiers sur mobile.
5. Remplacer les numéros provisoires du workflow par deux versions distinctes approuvées, puis seulement créer une release et traiter séparément les liens de soumission Geode Index.

Les scripts de packaging ont été testés avec des archives `.geode` synthétiques; un test de régression confirme notamment qu’un binaire `.ios.dylib` ne satisfait pas l’exigence macOS `.dylib`. Aucun binaire compilé ni ZIP de release réel n’a été produit dans ce workspace. Ne pas présenter le ZIP prévu comme déjà livré.
