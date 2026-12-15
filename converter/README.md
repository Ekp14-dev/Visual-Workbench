# Visual Workbench — convertisseur média

Petit site local pour normaliser les vidéos avant de les utiliser avec le mod Geode.

## Formats générés

- **Vidéo :** conteneur MP4, vidéo H.264/AVC en YUV 4:2:0, taille maximale sélectionnable (1080p par défaut), fréquence plafonnée à 30 i/s.
- **Son du MP4 :** AAC-LC, 44,1 kHz, stéréo.
- **Option :** extraction de la première piste audio en MP3 192 kbit/s, 44,1 kHz, stéréo.

Le décodeur Windows du mod demande à Media Foundation de décoder la première piste vidéo vers RGB32 et, si elle existe, la première piste audio vers PCM. Le profil H.264/AAC est choisi pour réduire les incompatibilités de codec. Si la source contient une piste audio, elle reste dans le MP4 en AAC même si l’export MP3 séparé est activé.

## Lancer le site en local

Prérequis : Node.js 20 ou plus récent et npm.

```sh
cd converter
npm install
npm run dev
```

Vite affiche ensuite l’adresse locale. Pour une version statique :

```sh
npm run build
npm run preview
```

## Confidentialité

Les vidéos et sons sélectionnés ne sont pas envoyés à un serveur : FFmpeg s’exécute dans le navigateur, dans WebAssembly. Au premier lancement, l’application télécharge depuis jsDelivr le moteur FFmpeg officiel (environ 32 Mo). Il faut donc une connexion internet au premier démarrage; le traitement du média reste local.

## Utilisation dans le mod

1. Télécharger le MP4 de sortie et le déposer dans `media/videos`.
2. Facultatif : déposer le MP3 de sortie dans `media/mp3`.
3. Actualiser la liste et choisir la vidéo dans le mod. Pour utiliser le MP3 séparé, le sélectionner et activer le remplacement MP3. Si le remplacement est désactivé, la piste AAC incluse dans le MP4 peut être utilisée par le mod.

> La conversion traite les codecs et le conteneur. Elle ne corrige pas un défaut de sélection, d’activation ou de chargement dans le mod. Pour les vidéos longues ou très lourdes, un encodeur FFmpeg natif sur PC sera plus rapide et consommera moins de mémoire qu’un navigateur.
