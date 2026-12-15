import { FFmpeg } from '@ffmpeg/ffmpeg';
import './style.css';

const CORE_BASE_URL = 'https://cdn.jsdelivr.net/npm/@ffmpeg/core@0.12.10/dist/esm';
const MAX_LOG_LINES = 160;

const $ = (selector) => document.querySelector(selector);
const fileInput = $('#fileInput');
const dropzone = $('#dropzone');
const browseButton = $('#browseButton');
const fileCard = $('#fileCard');
const fileName = $('#fileName');
const fileMeta = $('#fileMeta');
const removeFileButton = $('#removeFile');
const resolutionSelect = $('#resolutionSelect');
const extractAudio = $('#extractAudio');
const convertButton = $('#convertButton');
const convertButtonText = $('#convertButtonText');
const idleState = $('#idleState');
const progressState = $('#progressState');
const resultState = $('#resultState');
const statusTitle = $('#statusTitle');
const statusDetail = $('#statusDetail');
const progressFill = $('#progressFill');
const progressLabel = $('#progressLabel');
const progressPercent = $('#progressPercent');
const errorBox = $('#errorBox');
const videoDownload = $('#videoDownload');
const audioDownload = $('#audioDownload');
const videoDownloadName = $('#videoDownloadName');
const audioDownloadName = $('#audioDownloadName');
const resultSummary = $('#resultSummary');
const noAudioNote = $('#noAudioNote');
const logOutput = $('#logOutput');

let selectedFile = null;
let ffmpeg = null;
let engineLoaded = false;
let busy = false;
let latestAudioSeen = false;
let logLines = [];
let inputPreviewURL = null;
let outputURLs = [];

function formatBytes(bytes) {
  if (!Number.isFinite(bytes) || bytes < 0) return 'taille inconnue';
  if (bytes < 1024) return `${bytes} o`;
  const units = ['Ko', 'Mo', 'Go'];
  let value = bytes / 1024;
  let unit = 0;
  while (value >= 1024 && unit < units.length - 1) {
    value /= 1024;
    unit += 1;
  }
  return `${value.toLocaleString('fr-FR', { maximumFractionDigits: value < 10 ? 1 : 0 })} ${units[unit]}`;
}

function humanError(error) {
  const raw = error instanceof Error ? error.message : String(error ?? 'Erreur inconnue');
  const lowered = raw.toLowerCase();
  if (lowered.includes('fetch') || lowered.includes('network') || lowered.includes('failed to load')) {
    return 'Impossible de télécharger le moteur FFmpeg. Vérifie ta connexion internet, puis réessaie. Le média choisi, lui, n’est pas envoyé sur internet.';
  }
  if (lowered.includes('memory') || lowered.includes('allocate') || lowered.includes('out of bounds')) {
    return 'Le navigateur manque de mémoire pour ce fichier. Réessaie avec une taille de sortie plus basse, ou convertis la vidéo avec FFmpeg sur PC.';
  }
  if (lowered.includes('unknown encoder') || lowered.includes('libx264') || lowered.includes('encoder')) {
    return 'Le moteur FFmpeg n’a pas pu lancer l’encodeur vidéo. Ouvre le journal technique pour le détail, puis recharge la page et réessaie.';
  }
  return `La conversion a échoué. ${raw}`;
}

function setActionEnabled(enabled) {
  convertButton.disabled = !enabled || busy;
}

function setProgress({ title, detail, label = 'En cours', percent = null, error = '' }) {
  idleState.classList.add('hidden');
  resultState.classList.add('hidden');
  progressState.classList.remove('hidden');
  statusTitle.textContent = title;
  statusDetail.textContent = detail;
  progressLabel.textContent = label;
  errorBox.textContent = error;
  errorBox.classList.toggle('hidden', !error);
  if (Number.isFinite(percent)) {
    const value = Math.max(0, Math.min(100, percent));
    progressFill.classList.remove('indeterminate');
    progressFill.style.width = `${value}%`;
    progressPercent.textContent = `${Math.round(value)}%`;
  } else {
    progressFill.style.width = '';
    progressFill.classList.add('indeterminate');
    progressPercent.textContent = '—';
  }
}

function appendLog(message) {
  if (!message) return;
  const line = String(message).trim();
  if (!line) return;
  logLines.push(line);
  if (logLines.length > MAX_LOG_LINES) logLines = logLines.slice(-MAX_LOG_LINES);
  logOutput.textContent = logLines.join('\n');
  logOutput.scrollTop = logOutput.scrollHeight;
  if (/Stream #\d+:\d+.*Audio:/i.test(line)) latestAudioSeen = true;
}

function clearOutputLinks() {
  for (const url of outputURLs) URL.revokeObjectURL(url);
  outputURLs = [];
  videoDownload.removeAttribute('href');
  audioDownload.removeAttribute('href');
}

function resetOutput() {
  clearOutputLinks();
  idleState.classList.remove('hidden');
  progressState.classList.add('hidden');
  resultState.classList.add('hidden');
  noAudioNote.classList.add('hidden');
  progressFill.style.width = '0%';
  progressFill.classList.remove('indeterminate');
  errorBox.classList.add('hidden');
}

function safeStem(name) {
  const withoutExtension = name.replace(/\.[^.]+$/, '');
  const safe = withoutExtension
    .normalize('NFKD')
    .replace(/[\u0300-\u036f]/g, '')
    .replace(/[^a-zA-Z0-9._-]+/g, '_')
    .replace(/^[_\.]+|[_\.]+$/g, '')
    .slice(0, 80);
  return safe || 'visual-workbench-video';
}

function fileExtension(file) {
  const match = file.name.match(/\.([a-z0-9]{1,8})$/i);
  return match ? match[1].toLowerCase() : 'mp4';
}

function showFile(file) {
  selectedFile = file;
  fileInput.value = '';
  resetOutput();
  if (inputPreviewURL) URL.revokeObjectURL(inputPreviewURL);
  inputPreviewURL = URL.createObjectURL(file);
  fileName.textContent = file.name;
  fileMeta.textContent = `${formatBytes(file.size)} · ${file.type || `.${fileExtension(file)}`}`;
  fileCard.classList.remove('hidden');
  dropzone.classList.add('hidden');
  convertButton.classList.remove('is-working');
  convertButtonText.textContent = engineLoaded ? 'Convertir en format compatible' : 'Charger le moteur et convertir';
  setActionEnabled(true);
  logLines = [];
  appendLog(`Fichier prêt : ${file.name} (${formatBytes(file.size)}).`);
  if (file.size > 700 * 1024 * 1024) {
    appendLog('Attention : fichier très volumineux; la conversion en navigateur peut utiliser beaucoup de mémoire.');
  }
}

function removeSelectedFile() {
  if (busy) return;
  selectedFile = null;
  fileInput.value = '';
  if (inputPreviewURL) URL.revokeObjectURL(inputPreviewURL);
  inputPreviewURL = null;
  fileCard.classList.add('hidden');
  dropzone.classList.remove('hidden');
  convertButtonText.textContent = 'Choisis une vidéo pour commencer';
  setActionEnabled(false);
  resetOutput();
  logLines = [];
  logOutput.textContent = 'Les messages FFmpeg apparaîtront ici en cas de problème.';
}

async function toBlobURL(url, mimeType) {
  const response = await fetch(url, { cache: 'force-cache' });
  if (!response.ok) throw new Error(`HTTP ${response.status} lors du chargement de ${url}`);
  const bytes = await response.arrayBuffer();
  return URL.createObjectURL(new Blob([bytes], { type: mimeType }));
}

function makeFFmpeg() {
  if (ffmpeg) return ffmpeg;
  ffmpeg = new FFmpeg();
  ffmpeg.on('log', ({ message }) => appendLog(message));
  ffmpeg.on('progress', ({ progress }) => {
    if (!busy || !Number.isFinite(progress)) return;
    const value = Math.max(0, Math.min(98, progress * 100));
    if (value > 1) {
      progressFill.classList.remove('indeterminate');
      progressFill.style.width = `${value}%`;
      progressPercent.textContent = `${Math.round(value)}%`;
      progressLabel.textContent = 'Encodage estimé';
    }
  });
  return ffmpeg;
}

async function loadEngine() {
  if (engineLoaded) return;
  const instance = makeFFmpeg();
  setProgress({
    title: 'Chargement du moteur',
    detail: 'Téléchargement initial d’environ 32 Mo depuis jsDelivr…',
    label: 'Préparation FFmpeg',
  });
  let coreURL = '';
  let wasmURL = '';
  try {
    coreURL = await toBlobURL(`${CORE_BASE_URL}/ffmpeg-core.js`, 'text/javascript');
    wasmURL = await toBlobURL(`${CORE_BASE_URL}/ffmpeg-core.wasm`, 'application/wasm');
    await instance.load({ coreURL, wasmURL });
    engineLoaded = true;
  } finally {
    if (coreURL) URL.revokeObjectURL(coreURL);
    if (wasmURL) URL.revokeObjectURL(wasmURL);
  }
}

async function deleteIfPresent(instance, path) {
  try { await instance.deleteFile(path); } catch { /* absent dans le système de fichiers virtuel */ }
}

function showResult(videoBlob, mp3Blob, baseName, { audioDetected, audioExportFailed }) {
  clearOutputLinks();
  const mp4Name = `${baseName}_compatible.mp4`;
  const mp3Name = `${baseName}_musique.mp3`;
  const videoURL = URL.createObjectURL(videoBlob);
  outputURLs.push(videoURL);
  videoDownload.href = videoURL;
  videoDownload.download = mp4Name;
  videoDownloadName.textContent = mp4Name;
  videoDownload.classList.remove('hidden');

  if (mp3Blob) {
    const audioURL = URL.createObjectURL(mp3Blob);
    outputURLs.push(audioURL);
    audioDownload.href = audioURL;
    audioDownload.download = mp3Name;
    audioDownloadName.textContent = mp3Name;
    audioDownload.classList.remove('hidden');
    noAudioNote.classList.add('hidden');
    resultSummary.textContent = 'Le MP4 et sa piste son sont prêts; le MP3 séparé est aussi disponible.';
  } else {
    audioDownload.classList.add('hidden');
    if (extractAudio.checked && audioDetected && audioExportFailed) {
      noAudioNote.textContent = 'La piste audio existe, mais son export MP3 a échoué. Elle reste dans le MP4 en AAC; consulte le journal technique.';
      noAudioNote.classList.remove('hidden');
    } else if (extractAudio.checked && !audioDetected) {
      noAudioNote.textContent = 'Aucune piste audio n’a été détectée dans cette vidéo : seul le MP4 a été créé.';
      noAudioNote.classList.remove('hidden');
    } else {
      noAudioNote.classList.add('hidden');
    }
    resultSummary.textContent = 'Le MP4 compatible est prêt.';
  }
  progressState.classList.add('hidden');
  idleState.classList.add('hidden');
  resultState.classList.remove('hidden');
}

async function convert() {
  if (!selectedFile || busy) return;
  busy = true;
  setActionEnabled(false);
  convertButtonText.textContent = 'Conversion en cours…';
  errorBox.classList.add('hidden');
  resultState.classList.add('hidden');
  noAudioNote.classList.add('hidden');
  latestAudioSeen = false;
  logLines = [];
  logOutput.textContent = '';

  const instance = makeFFmpeg();
  const ext = fileExtension(selectedFile);
  const inputPath = `input.${ext}`;
  const outputVideoPath = 'visual-workbench-compatible.mp4';
  const outputAudioPath = 'visual-workbench-music.mp3';
  const selectedHeight = Number.parseInt(resolutionSelect.value, 10) || 1080;
  const maxWidth = selectedHeight >= 1080 ? 1920 : selectedHeight >= 720 ? 1280 : 854;
  const baseName = safeStem(selectedFile.name);
  let videoBlob = null;
  let mp3Blob = null;
  let audioExportFailed = false;

  try {
    if (!engineLoaded) await loadEngine();
    setProgress({ title: 'Lecture du fichier', detail: 'Préparation de la vidéo dans la mémoire du navigateur…', label: 'Lecture' });
    await deleteIfPresent(instance, inputPath);
    await deleteIfPresent(instance, outputVideoPath);
    await deleteIfPresent(instance, outputAudioPath);
    const inputBytes = new Uint8Array(await selectedFile.arrayBuffer());
    const inputSize = inputBytes.byteLength;
    await instance.writeFile(inputPath, inputBytes);
    // writeFile transfers the ArrayBuffer to the FFmpeg worker, detaching it from this thread.
    appendLog(`Entrée chargée dans le navigateur : ${formatBytes(inputSize)}.`);

    setProgress({ title: 'Conversion vidéo', detail: `H.264 / MP4 · maximum ${selectedHeight}p · 30 i/s`, label: 'Encodage vidéo' });
    const videoArgs = [
      '-hide_banner', '-y', '-i', inputPath,
      '-map', '0:v:0', '-map', '0:a:0?', '-sn', '-dn',
      '-vf', `scale=w='min(${maxWidth},iw)':h='min(${selectedHeight},ih)':force_original_aspect_ratio=decrease:force_divisible_by=2,fps=30`,
      '-c:v', 'libx264', '-preset', 'ultrafast', '-crf', '23', '-profile:v', 'baseline', '-pix_fmt', 'yuv420p',
      '-c:a', 'aac', '-b:a', '160k', '-ar', '44100', '-ac', '2',
      '-movflags', '+faststart', '-max_muxing_queue_size', '1024', outputVideoPath,
    ];
    const videoExitCode = await instance.exec(videoArgs);
    if (videoExitCode !== 0) throw new Error(`FFmpeg a terminé l’encodage vidéo avec le code ${videoExitCode}.`);

    setProgress({ title: 'Préparation du MP4', detail: 'Création du fichier à télécharger…', label: 'Lecture de la sortie', percent: 96 });
    const videoData = await instance.readFile(outputVideoPath);
    videoBlob = new Blob([videoData], { type: 'video/mp4' });

    if (extractAudio.checked && latestAudioSeen) {
      setProgress({ title: 'Extraction de la musique', detail: 'Création d’un MP3 séparé pour le dossier media/mp3…', label: 'Encodage MP3' });
      const audioExitCode = await instance.exec([
        '-hide_banner', '-y', '-i', inputPath,
        '-map', '0:a:0', '-vn', '-c:a', 'libmp3lame', '-b:a', '192k', '-ar', '44100', '-ac', '2', outputAudioPath,
      ]);
      if (audioExitCode === 0) {
        const audioData = await instance.readFile(outputAudioPath);
        mp3Blob = new Blob([audioData], { type: 'audio/mpeg' });
      } else {
        audioExportFailed = true;
        appendLog(`L’extraction MP3 a été ignorée (code FFmpeg ${audioExitCode}); le MP4 reste prêt.`);
      }
    }

    showResult(videoBlob, mp3Blob, baseName, {
      audioDetected: latestAudioSeen,
      audioExportFailed,
    });
    appendLog(`Terminé : ${baseName}_compatible.mp4${mp3Blob ? ` et ${baseName}_musique.mp3` : ''}.`);
    $('#logDetails').open = true;
  } catch (error) {
    console.error(error);
    setProgress({
      title: 'Conversion interrompue',
      detail: 'Le fichier n’a pas pu être converti.',
      label: 'Erreur',
      error: humanError(error),
    });
    appendLog(`ERREUR : ${error instanceof Error ? error.message : String(error)}`);
    $('#logDetails').open = true;
  } finally {
    await deleteIfPresent(instance, inputPath);
    await deleteIfPresent(instance, outputVideoPath);
    await deleteIfPresent(instance, outputAudioPath);
    busy = false;
    convertButtonText.textContent = engineLoaded ? 'Convertir en format compatible' : 'Charger le moteur et convertir';
    setActionEnabled(Boolean(selectedFile));
  }
}

function acceptFile(file) {
  if (!file) return;
  const allowed = /\.(mp4|m4v|mov|mkv|webm|avi)$/i.test(file.name) || file.type.startsWith('video/');
  if (!allowed) {
    setProgress({
      title: 'Format non reconnu',
      detail: 'Choisis une vidéo MP4, MOV, MKV, WebM ou AVI.',
      label: 'Fichier refusé',
      error: 'Ce convertisseur attend un fichier vidéo. Les MP3 ne sont pas acceptés ici; la piste audio sera extraite depuis le MP4 si elle existe.',
    });
    return;
  }
  showFile(file);
}

browseButton.addEventListener('click', (event) => {
  event.stopPropagation();
  fileInput.click();
});

dropzone.addEventListener('click', () => fileInput.click());
dropzone.addEventListener('keydown', (event) => {
  if (event.key === 'Enter' || event.key === ' ') {
    event.preventDefault();
    fileInput.click();
  }
});
fileInput.addEventListener('change', () => acceptFile(fileInput.files?.[0]));
removeFileButton.addEventListener('click', removeSelectedFile);
convertButton.addEventListener('click', convert);

for (const eventName of ['dragenter', 'dragover']) {
  dropzone.addEventListener(eventName, (event) => {
    event.preventDefault();
    dropzone.classList.add('is-dragover');
  });
}
for (const eventName of ['dragleave', 'drop']) {
  dropzone.addEventListener(eventName, (event) => {
    event.preventDefault();
    dropzone.classList.remove('is-dragover');
  });
}
dropzone.addEventListener('drop', (event) => {
  acceptFile(event.dataTransfer?.files?.[0]);
});

window.addEventListener('beforeunload', () => {
  if (inputPreviewURL) URL.revokeObjectURL(inputPreviewURL);
  clearOutputLinks();
  try { ffmpeg?.terminate(); } catch { /* fermeture de page */ }
});
