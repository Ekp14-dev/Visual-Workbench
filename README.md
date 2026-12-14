# Oshi Visual Workbench — Windows / GD 2.2081

Mod Geode autonome pour **Geometry Dash 2.2081, Windows 64 bits, Geode v5.11.2**. Son interface s'inspire visuellement d'Eclipse 2, mais le mod est autonome et **ne dépend pas d'Eclipse**.

## Dans le jeu

Appuyez sur **²** pour ouvrir ou fermer le panneau depuis les menus ou pendant un niveau. Le raccourci Geode par défaut est `OEM3`, choisi pour le clavier français AZERTY. Si cette touche ne correspond pas à `²` sur votre configuration, modifiez **Open Video / MP3 menu** dans les réglages du mod Geode.

L'interface ne contient pour l'instant que les deux panneaux demandés :

### Video

- **Open MP4 folder** ouvre dans l'Explorateur le dossier vidéo du mod.
- Copiez-y autant de fichiers `.mp4` que nécessaire, puis cliquez sur **Refresh**.
- Cliquez sur un fichier pour l'utiliser comme arrière-plan du menu principal. **No video** rétablit le fond normal du jeu.
- **End: repeat this video** relance la vidéo en boucle. **End: play next** passe au fichier suivant dans l'ordre alphabétique et revient au premier après le dernier.

### MP3

- **Open MP3 folder** ouvre le dossier de musique du mod.
- Copiez-y les fichiers `.mp3`, cliquez sur **Refresh**, puis sélectionnez un titre.
- **Use MP3 instead (MP4 muted)** remplace la musique du menu par le MP3 sélectionné et coupe l'audio intégré au MP4.
- Lorsque cette option est désactivée, le mod privilégie l'audio du MP4. Si la vidéo n'a pas de piste audio lisible, la musique normale du menu (`menuLoop.mp3`) continue.

Le mod ne remplace pas `Resources/menuLoop.mp3` sur le disque : il redirige la lecture quand la couche du menu principal est active. Windows Media Foundation extrait l'audio MP4 dans un cache WAV temporaire. Lors de la première lecture, la vidéo attend la fin de l'extraction, puis l'audio démarre avec la première image affichée afin de limiter le décalage. Les lectures suivantes peuvent réutiliser le cache. Celui-ci est supprimé au chargement du mod et à la fermeture de Geometry Dash.

## Dossiers

Le mod crée ses dossiers dans son répertoire de configuration Geode, séparé du dossier `Resources` du jeu :

```text
<Geode config>/oshi.visual-workbench/media/videos/
<Geode config>/oshi.visual-workbench/media/mp3/
```

Les boutons de l'interface ouvrent les chemins exacts utilisés par votre installation. Les fichiers doivent être placés directement dans ces dossiers, pas dans des sous-dossiers.

La fonction préexistante de remplacement local des textures reste disponible séparément, sans dépendance à Texture Workshop ni à Texture Loader :

```text
<Geode config>/oshi.visual-workbench/texture-pack/
```

Placez-y des fichiers PNG/PLIST de remplacement sous leurs noms de ressources d'origine, puis redémarrez Geometry Dash. Cette méthode s'applique aux ressources qui passent par le système standard de recherche de fichiers Cocos; certains mods peuvent charger leurs ressources par des méthodes personnalisées qui contournent ce pack. Ce système n'ajoute pas de troisième panneau à l'interface.

## Construire le package `.geode` avec GitHub Actions

1. Décompressez cette archive source.
2. Créez un dépôt GitHub et téléversez le **contenu** du dossier de projet à sa racine, y compris `.github/workflows/build.yml`.
3. Ouvrez **Actions** et lancez **Build Oshi Visual Workbench**, ou poussez les fichiers sur `main` / `master`.
4. Après un build réussi, téléchargez l'artefact **Oshi-Visual-Workbench-Win64**. Il contient le package `.geode`.
5. Installez le `.geode` avec Geode, puis redémarrez Geometry Dash.

Le workflow cible Win64 et utilise la version du SDK indiquée dans `mod.json`.

## État de validation

Les métadonnées ciblent GD 2.2081 et Geode v5.11.2. Le dernier build GitHub Actions a réussi la configuration CMake et compilé `src/main.cpp`; les deux décodeurs Media Foundation échouaient ensuite car `mfreadwrite.h` ne voyait pas les déclarations `IMFMediaSource` et `IMFMediaSink`. L'include `mfidl.h` a été ajouté avant `mfreadwrite.h` et la définition redondante de `NOMINMAX` est maintenant protégée. **Ce correctif n'a pas encore été recompilé, et aucun test en jeu n'a été effectué** : relancez le workflow pour vérifier la compilation complète.

Le format H.264 en MP4 est le choix le plus sûr pour Windows Media Foundation. Aucun fichier vidéo ni MP3 n'a été fourni avec le projet.
