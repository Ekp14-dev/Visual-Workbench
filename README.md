# Oshi Visual Workbench 0.4.0 — Windows / GD 2.2081

Mod Geode expérimental pour **Geometry Dash 2.2081, Windows 64 bits et Geode v5.11.2**. Eclipse v1.9.4 ou compatible est requis. **Toutes les commandes vidéo et musique sont dans l’onglet Eclipse `Video / MP3`** : aucun panneau séparé et aucun raccourci `O`.

## Utilisation dans Eclipse

1. Ouvre Eclipse, puis l’onglet **Video / MP3**.
2. Clique sur **Ouvrir le dossier des vidéos MP4** ou **Ouvrir le dossier de musique MP3**. Copie les fichiers directement dans ces dossiers, puis clique sur **Actualiser les listes de médias**.
3. La liste affiche six fichiers par page. Choisis **Sélectionner la vidéo 1–6** ou **Sélectionner le MP3 1–6** correspondant au nom affiché juste au-dessus. Utilise les boutons de page précédente/suivante pour parcourir la liste.
4. **Répéter la vidéo sélectionnée** fait boucler la vidéo. Si cette option est désactivée, le mod passe au MP4 suivant à la fin.
5. Pour remplacer le son de la vidéo, sélectionne un MP3 puis active **Utiliser le MP3 sélectionné à la place du son vidéo**. Si l’option est désactivée, l’audio intégré au MP4 est utilisé lorsqu’il est lisible.
6. **Utiliser le fond Geometry Dash normal** efface la sélection vidéo.

L’étiquette **État vidéo** indique l’ouverture/décodage, la lecture ou l’erreur détectée. Si aucune image n’arrive en cinq secondes, elle le signale; consulte aussi le journal Geode pour le détail.

## Format vidéo recommandé

Le décodeur Windows utilise Media Foundation et demande la conversion du flux vidéo vers RGB32 avant de créer les textures Cocos. Utilise un fichier **MP4 avec vidéo H.264/AVC, format pixel YUV 4:2:0 (`yuv420p`)**. Le convertisseur fourni séparément dans `OshiNoKo-Media-Converter.zip` peut produire ce format et extraire un MP3.

Le mod ne remplace pas `Resources/menuLoop.mp3` sur le disque : il redirige l’audio pendant que la couche du menu principal est active. Si le MP4 contient une piste audio, celle-ci est extraite en WAV dans un cache temporaire en arrière-plan; une fois l’extraction prête, la vidéo repart de sa première image afin de synchroniser l’image et le son. Le cache est supprimé au chargement du mod et à la fermeture du jeu.

## Emplacements des fichiers

Le mod crée ces dossiers dans son répertoire de configuration Geode :

```text
<Geode config>/oshi.visual-workbench/media/videos/
<Geode config>/oshi.visual-workbench/media/mp3/
