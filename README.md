# Visual Workbench

![Visual Workbench logo](logo.png)

<p align="center">
  <a href="https://github.com/Ekp14-dev/Visual-Workbench/releases/latest"><img alt="Latest release" src="https://img.shields.io/github/v/release/Ekp14-dev/Visual-Workbench?style=for-the-badge&label=latest%20release"></a>
  <a href="https://github.com/Ekp14-dev/Visual-Workbench/releases"><img alt="Total release downloads" src="https://img.shields.io/github/downloads/Ekp14-dev/Visual-Workbench/total?style=for-the-badge&label=downloads"></a>
  <a href="https://github.com/Ekp14-dev/Visual-Workbench/stargazers"><img alt="GitHub stars" src="https://img.shields.io/github/stars/Ekp14-dev/Visual-Workbench?style=for-the-badge&label=stars"></a>
  <a href="https://github.com/Ekp14-dev/Visual-Workbench/forks"><img alt="GitHub forks" src="https://img.shields.io/github/forks/Ekp14-dev/Visual-Workbench?style=for-the-badge&label=forks"></a>
  <a href="https://github.com/Ekp14-dev/Visual-Workbench/actions/workflows/platform-port-smoke.yml"><img alt="Platform smoke test status" src="https://img.shields.io/github/actions/workflow/status/Ekp14-dev/Visual-Workbench/platform-port-smoke.yml?branch=main&style=for-the-badge&label=platform%20smoke%20test"></a>
</p>

<p align="center">
  <a href="https://github.com/Ekp14-dev/Visual-Workbench"><img alt="Approximate repository visitor count" src="https://visitor-badge.laobi.icu/badge?page_id=Ekp14-dev.Visual-Workbench"></a>
</p>

**By EKP** · A Geode mod for [Geometry Dash](https://store.steampowered.com/app/322170/Geometry_Dash/), built with the [Geode project](https://github.com/geode-sdk/geode). Visual Workbench lets you choose video backgrounds for the main menu and supported navigation screens, manage music, and override selected local textures. Media controls are available in **Eclipse → Video / MP3**; there is no separate panel and no `O` hotkey.

> **Project identity:** The display name is `Visual Workbench` and the developer is `EKP`. The Geode ID remains `oshi.visual-workbench` so existing installations keep their configuration folder and settings. Do not change this ID as part of a simple rebrand.

> **Metrics note:** Stars, downloads, release version, forks, and CI status use live badges. The visitor counter is provided by a third party and is approximate; it counts badge requests, not verified unique people. GitHub's official [repository traffic graph](https://docs.github.com/en/repositories/viewing-activity-and-data-for-your-repository/viewing-traffic-to-a-repository) is available to people with push access and covers the previous 14 days.

## Compatibility and release status

| Geometry Dash | Geode | CI targets | Current status |
| --- | --- | --- | --- |
| 2.2081 | 5.11.2 | Windows x64, macOS, iOS, Android 32-bit, Android 64-bit | All five compile/link jobs passed in the latest smoke test; full runtime coverage is still pending. |
| 2.2091 | 6.1.0 | Windows x64, macOS, iOS, Android 32-bit, Android 64-bit | All five compile/link jobs passed in the latest smoke test; full runtime coverage is still pending. |

- **Published release:** [V0.5.0](https://github.com/Ekp14-dev/Visual-Workbench/releases/tag/V0.5.0) contains ten separate platform ZIPs: five targets for each Geometry Dash track. Choose the archive matching both your game version and operating system.
- **Smoke test:** all 10 target builds and the packaging-tooling tests passed in [Platform port compile smoke test #2](https://github.com/Ekp14-dev/Visual-Workbench/actions/runs/49680816097). The iOS build fixes are included in that successful run.
- **Universal bundle:** the final combine step did not complete because `changelog.md` differs between platform packages. The release therefore contains individual platform packages, not two universal `.geode` files or a single combined ZIP. The compile results remain green; the outstanding issue is package-file consistency during combination.
- CI results confirm compilation and linking only. They do not replace in-game testing on every supported platform, device, codec, resolution, or audio track.
- **Android:** the NDK backends use `AImageReader` and require Android API 24 or later.
- **Eclipse:** v1.9.4 or a compatible version is a required in-game dependency.
- **Linux:** deferred; it is not part of the current target matrix.

The checked-in root `mod.json` is intentionally unchanged: it remains the published v0.4.1 profile for Windows x64 / Geometry Dash 2.2081 / Geode 5.11.2. CI generates target-specific metadata in disposable runners. See the [changelog](changelog.md) and the [multiplatform porting notes (French)](PORTAGE-2.2091-MULTIPLATEFORME.md) for additional history.

## Features

### Video backgrounds

- The video selected in Eclipse can be used on the main menu and supported screens: `CreatorLayer`, `Saved Levels`, `My Levels`, `Map Packs`, `Featured`, `Top Lists`, `Quick Search`, and leaderboards.
- Refresh the media list after adding or removing an MP4. The list is paginated, showing six files at a time.
- Loop the selected video, or play the next MP4 when looping is disabled.
- Clear the selection to restore the normal Geometry Dash background.
- Video and tint render beneath the interface. The image is uniformly scaled to cover the viewport; excess edges are centered and cropped rather than stretching the image.
- Screen tints: CreatorLayer blue `#2588FF` (12%); Saved Levels and My Levels cyan `#26C6DA` (12%); Map Packs, Featured, Top Lists, Quick Search, and leaderboards blue-violet `#5B6EFF` (10%).

### Geode Mods page

- The **Video background on Geode Mods page** setting is disabled by default.
- When enabled, it uses the same MP4 selected in Eclipse and applies a mauve tint `#AA73D8` at 10% opacity.
- When disabled, Visual Workbench stops its video and audio playback and restores the Geode theme background.

### Music

- Select a separate MP3 in Eclipse and use it as the replacement soundtrack.
- If MP3 replacement is disabled, the mod tries to use the MP4's audio track when one is present and decodable.
- MP4 audio is extracted in the background to a temporary WAV cache. When the audio is ready, video playback restarts from the beginning to resynchronize picture and sound.
- The audio player is shared across supported screens so transitions do not interrupt playback; stopping is delayed briefly to let the next screen take over.
- The temporary audio cache is cleared when the mod loads and when the game closes.
- The mod does not replace or modify `Resources/menuLoop.mp3` on disk.

### Local texture overrides

- The mod can mount the `texture-pack` folder before game resources load.
- Place PNG/PLIST files there using the original resource names, then restart Geometry Dash.
- Some mods load textures through custom systems that can bypass the local pack, so not every resource is guaranteed to be replaceable.

## Installation and first use

1. Install Geometry Dash and the Geode version matching the package you intend to use:
   - Geometry Dash 2.2081 → Geode 5.11.2.
   - Geometry Dash 2.2091 → Geode 6.1.0.
2. Install Eclipse v1.9.4 or a compatible version. Eclipse is required.
3. Open the [V0.5.0 release](https://github.com/Ekp14-dev/Visual-Workbench/releases/tag/V0.5.0) and download the ZIP matching your Geometry Dash version and platform, for example `geode-22081-win64.zip` or `geode-22091-ios.zip`.
4. Extract the included `.geode` package and install it with Geode.
5. Launch the game and open **Eclipse → Video / MP3**. Use the mod controls to open the MP4 video or MP3 music folder.
6. Copy media files directly into the opened folders. Nested folders are not scanned.
7. Return to Eclipse, refresh the media lists, and select the desired file.
8. To use a separate MP3, select it and enable the MP3 replacement option. If that option is disabled, the MP4 is used as the audio source when possible.
9. To show video on the Geode Mods page, enable the corresponding setting in Visual Workbench's settings. It is off by default; disabling it stops the background video and audio.

Media lists show six files at a time. Use the previous/next controls to browse more files. The selected-video indicator and video status report what is active and whether decoding is working.

## Files created at runtime

All media is stored in the mod's Geode configuration folder. The stable mod ID determines its path:

```text
<Geode config>/oshi.visual-workbench/
├── media/
│   ├── videos/       MP4 files used as backgrounds on supported screens
│   ├── mp3/          MP3 files available as replacement audio
│   ├── audio-cache/  temporary WAV audio extracted from MP4 files
│   └── menu-video-decoded-first-frame.bmp  diagnostic image of the first decoded frame
└── texture-pack/     local PNG/PLIST texture overrides
```

The diagnostic BMP is overwritten when another video is loaded. It helps distinguish decoded-pixel issues from rendering issues; it is not required for playback and can be deleted. The Geode log also records dimensions, stride, texture size, scale, and render coordinates.

## Video formats and the included converter

The native decoders read the first video track and convert frames to RGBA for Cocos rendering: Media Foundation on Windows, AVFoundation on macOS/iOS, and MediaCodec/MediaExtractor with AImageReader on Android. Recommended settings across targets:

- **Container:** MP4.
- **Video:** H.264/AVC with `yuv420p` pixel format.
- **Frame rate:** a reasonable rate; background updates are limited to about 30 frames per second.
- **MP4 audio:** AAC-LC, if the source contains an audio track.

Supported codecs depend on the operating system and device. Media Foundation relies on codecs installed on Windows; Android relies on the device's MediaCodec decoders. Other MP4 encodings may work but are not guaranteed. If a video will not start, convert it to the profile above. Mobile backends still need real-device runtime testing.

The repository includes a local video-conversion app in [`converter/`](converter/). It accepts MP4, M4V, MOV, MKV, WebM, and AVI. From that directory, run:

```sh
npm install
npm run dev
```

The app preserves the source aspect ratio and offers maximum sizes of 1080p, 720p, or 480p. Video output is H.264/AVC (`yuv420p`), capped at 30 fps. Included audio is AAC-LC at 160 kbit/s, 44.1 kHz stereo. A separate 192 kbit/s, 44.1 kHz stereo MP3 export is optional. If the source has no audio, only an MP4 is created; if MP3 export fails, AAC audio remains in the MP4. `npm run build` creates the static site.

**Converter privacy:** the selected video file is not uploaded to a server; FFmpeg runs in the browser through WebAssembly. On first launch, the browser downloads the FFmpeg engine from jsDelivr (about 32 MB), so an Internet connection is needed at that time. Copy downloaded files into `media/videos` and, if needed, `media/mp3`.

## Troubleshooting

### No files appear in Eclipse

- Make sure the file is directly inside `media/videos` or `media/mp3` and has the `.mp4` or `.mp3` extension.
- Refresh the media lists.
- If a file was moved after selection, select it again.

### The video background does not start

- Wait a few seconds and check the video status.
- Check the Geode log. The Windows backend reports the Media Foundation format, buffer size, and stride; mobile backends report native errors. The mod also logs texture dimensions and Cocos transforms.
- Try converting the video to MP4 H.264/AVC with `yuv420p`.
- If the first decoded frame looks wrong, compare `menu-video-decoded-first-frame.bmp` with the source. If the BMP is correct but the in-game image is not, the issue is likely downstream of decoding, in texture upload or rendering.

### There is no sound

- Check that the MP4 contains an audio track and that the system's native decoder can read it.
- For separate replacement audio, select an MP3 first and then enable its replacement option in Eclipse.
- If MP4 audio extraction fails, convert the audio to MP3 and use the separate MP3 replacement.

### A texture does not change

- Check the original resource name and path, then restart the game.
- Some resources are loaded by custom methods and do not use the pack mounted by the mod.

## Building and CI

The root `mod.json` preserves the published Windows x64 / Geometry Dash 2.2081 / Geode 5.11.2 profile. The legacy `.github/workflows/build.yml` workflow still creates the historical `Visual-Workbench-Win64` artifact.

The multiplatform builds use CMake, a C++23 compiler, and the matching Geode SDK:

- `.github/workflows/platform-port-smoke.yml` manually compiles the ten game-version/platform combinations and runs packaging tests. The latest run passed all ten compile/link jobs.
- `.github/workflows/build-dual-gd-bundle.yml` builds ten platform packages, combines the five platform binaries for each Geometry Dash version into two universal `.geode` files, and packages those into one ZIP. The latest run stopped at the combine stage because the `changelog.md` file differed between platform packages; use the individual release assets until that consistency issue is fixed.

The bundle workflow only creates a downloadable Actions artifact; it does not create a GitHub Release or submit either package to the Geode Index. Its default per-track mod versions are v0.4.2 for GD 2.2081 and v0.5.0 for GD 2.2091. The metadata-generation script writes temporary target metadata without changing the checked-in root `mod.json`.

Android builds use Android API 24 as the minimum. Linux is not included. Synthetic packaging tests can be run from the repository root:

```sh
python -m unittest discover -s tests -v
```

These tests validate metadata and synthetic archive structures; they do not compile the game mod or prove in-game compatibility. Eclipse v1.9.4 public API headers are kept under `include/eclipse.eclipse-menu/include` as a deterministic fallback when Geode's dependency cache is missing them. The headers do not replace the Eclipse mod, which must still be installed in-game.

To build the existing Windows profile locally with the Geode CLI:

```sh
geode build
```

Or use CMake from the repository root:

```sh
cmake -B build
cmake --build build --config RelWithDebInfo
```

## Repository layout

```text
.
├── .github/workflows/
│   ├── build.yml
│   ├── build-dual-gd-bundle.yml
│   └── platform-port-smoke.yml
├── converter/
│   ├── .gitignore
│   ├── README.md
│   ├── index.html
│   ├── package-lock.json
│   ├── package.json
│   ├── vite.config.js
│   └── src/
│       ├── main.js
│       └── style.css
├── include/eclipse.eclipse-menu/
│   ├── include/
│   │   ├── components.hpp
│   │   ├── config.hpp
│   │   ├── eclipse.hpp
│   │   ├── events.hpp
│   │   ├── labels.hpp
│   │   └── modules.hpp
│   ├── LICENSE.md
│   └── README.md
├── src/
│   ├── compat/GeodeCompat.hpp
│   ├── media/
│   │   ├── AndroidMediaDecoder.cpp
│   │   ├── AppleMediaDecoder.mm
│   │   ├── DecoderInterfaces.hpp
│   │   ├── MediaDecoderFactory.cpp
│   │   ├── WinAudioDecoder.cpp
│   │   ├── WinAudioDecoder.hpp
│   │   ├── WinVideoDecoder.cpp
│   │   └── WinVideoDecoder.hpp
│   └── main.cpp
├── tests/
│   └── test_package_dual_gd_release.py
├── tools/
│   ├── combine_platform_geodes.py
│   ├── package_dual_gd_release.py
│   ├── prepare_target_metadata.py
│   └── stage_geode.py
├── .gitignore
├── CMakeLists.txt
├── LICENSE
├── PORTAGE-2.2091-MULTIPLATEFORME.md
├── README.md
├── about.md
├── changelog.md
├── logo.png
├── mod.json
└── release-targets.json
```

## License

Visual Workbench's project code is released under the **MIT License**; see [`LICENSE`](LICENSE). The vendored Eclipse API headers under `include/eclipse.eclipse-menu/` are third-party files under the **Eclipse Public License 2.0**; their separate terms are in [`include/eclipse.eclipse-menu/LICENSE.md`](include/eclipse.eclipse-menu/LICENSE.md). The MIT license for Visual Workbench does not replace or relicense those headers.
