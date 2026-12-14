# Oshi Visual Workbench — Windows / GD 2.2081

Mod Geode pour **Geometry Dash 2.2081, Windows 64 bits, Geode v5.11.2**. Il ajoute un onglet **Oshi Visual Workbench** au menu Eclipse grâce à son API (version compatible Eclipse v1.9.4). Eclipse est une dépendance facultative : le raccourci et le panneau du mod restent utilisables sans lui.

## Dans le jeu

Appuyez sur **O** pour ouvrir ou fermer le panneau depuis les menus ou pendant un niveau. Le raccourci Geode par défaut est `O`; vous pouvez le modifier dans les réglages du mod. Si Eclipse v1.9.4 est installé, son onglet **Oshi Visual Workbench** propose aussi **Open Video / MP3 selector** et les raccourcis vers les dossiers. Sans Eclipse, le panneau s'ouvre toujours avec O.

L'interface de sélection contient les deux panneaux demandés :

### Video

- **Open MP4 folder** ouvre dans l'Explorateur le dossier vidéo du mod.
- Copiez-y autant de fichiers `.mp4` que nécessaire, puis cliquez sur **Refresh**.
- Cliquez sur un fichier pour l'utiliser comme arrière-plan du menu principal. **No video** rétablit le fond normal du jeu.
- **End: repeat this video** relance la vidéo en boucle. **End: play next** passe au fichier suivant dans l'ordre alphabétique et revient au premier après le dernier.

### MP3

- **Open MP3 folder** ouvre le dossier de musique du mod.
- Copiez-y les fichiers `.mp3`, cliquez sur **Refresh**, puis sélectionnez un titre.
- Sélectionner une ligne MP3 mémorise le titre, mais ne le joue pas tant que **Use MP3 instead (MP4 muted)** est sur **ON**. Cette option remplace la musique du menu par le MP3 sélectionné et coupe l'audio intégré au MP4.
- Quand l'option est sur **OFF**, le mod privilégie l'audio du MP4. Si la vidéo n'a pas de piste audio lisible, la musique normale du menu (`menuLoop.mp3`) continue.

Le mod ne remplace pas `Resources/menuLoop.mp3` sur le disque : il redirige la lecture quand la couche du menu principal est active. Windows Media Foundation extrait l'audio MP4 dans un cache WAV temporaire, en arrière-plan pour que la vidéo démarre sans attendre. Une fois l'extraction terminée, la vidéo repart de sa première image pour synchroniser l'audio. Le cache est supprimé au chargement du mod et à la fermeture de Geometry Dash.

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

Les métadonnées ciblent GD 2.2081 et Geode v5.11.2. Le build Media Foundation précédent a été confirmé par l'utilisateur; les médias apparaissent maintenant dans les listes, mais la dernière capture montre que la vidéo ne semble pas s'appliquer et que le remplacement MP3 est sur **OFF**. La version v0.3.0 ajoute un onglet Eclipse via l'API optionnelle v1.9.4, avec un bouton qui ouvre le sélecteur existant et deux boutons de dossiers. Elle conserve l'ouverture autonome avec O. Elle reprend également les correctifs v0.2.3 pour les IDs et l'ordre d'affichage du fond, ainsi que le démarrage vidéo pendant l'extraction audio. **Les versions v0.2.3 et v0.3.0 n'ont pas encore été compilées ni vérifiées en jeu**; reconstruisez avant de tester.

Si le fond reste invisible, le journal Geode indique si le nœud de fond a été trouvé, si une première image a été décodée ou si Media Foundation a signalé une erreur. Pour le remplacement MP3, sélectionnez un titre puis mettez l'option sur **ON**. Le format H.264 en MP4 reste le choix le plus sûr. Aucun média n'est inclus dans l'archive source.
