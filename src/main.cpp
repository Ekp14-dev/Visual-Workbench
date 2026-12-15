#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <Geode/Geode.hpp>
#include <Geode/binding/FMODAudioEngine.hpp>
#include <Geode/binding/GJSearchObject.hpp>
#include <Geode/cocos/platform/CCFileUtils.h>
#include <Geode/cocos/layers_scenes_transitions_nodes/CCLayer.h>
#include <Geode/cocos/CCScheduler.h>
#include <Geode/cocos/sprite_nodes/CCSprite.h>
#include <Geode/cocos/textures/CCTexture2D.h>
#include <Geode/loader/GameEvent.hpp>
#include <Geode/loader/SettingV3.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/CreatorLayer.hpp>
#include <Geode/modify/LevelBrowserLayer.hpp>
#include <Geode/modify/LevelSearchLayer.hpp>
#include <Geode/modify/LeaderboardsLayer.hpp>
#include <Geode/utils/ColorProvider.hpp>
#include <Geode/utils/file.hpp>
#include <Geode/utils/string.hpp>
#include <eclipse.eclipse-menu/include/eclipse.hpp>

#include "compat/GeodeCompat.hpp"
#include "media/DecoderInterfaces.hpp"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <limits>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

using namespace geode::prelude;

namespace {
constexpr char kTexturePackId[] = "oshi.visual-workbench.local-overrides";
constexpr char kTextureFolderNote[] =
    "Drop replacement PNG/PLIST files here using their original resource names.\n"
    "For mod assets, create a subfolder named with the exact Geode mod ID.\n"
    "Restart Geometry Dash after editing files.\n";
constexpr std::size_t kEclipseFilesPerPage = 6;
constexpr char kEclipseRepeatToggleId[] = "oshi.visual-workbench.video-repeat";
constexpr char kEclipseMp3ToggleId[] = "oshi.visual-workbench.use-mp3";
// GJSearchObject::SearchType values in Geometry Dash 2.2081.
constexpr int kSearchTypeFeatured = 6;       // Top Lists also uses Featured with m_searchMode=1.
constexpr int kSearchTypeMapPack = 9;
constexpr int kSearchTypeMapPackOnClick = 10;
constexpr int kSearchTypeTopListsLegacy = 20;
constexpr int kSearchTypeFeaturedGDW = 17;
constexpr int kSearchTypeFeaturedLite = 28;
constexpr int kSearchTypeMyLevels = 98;
constexpr int kSearchTypeSavedLevels = 99;

struct WorkbenchPaths {
    std::filesystem::path root;
    std::filesystem::path texturePack;
    std::filesystem::path media;
    std::filesystem::path videos;
    std::filesystem::path mp3s;
    std::filesystem::path audioCache;
};

class MenuMediaLayer;

enum class TintGroup {
    None,
    TileHub,
    LocalLibrary,
    OnlineDiscovery,
    GeodeMods,
};

MenuMediaLayer* g_activeMediaLayer = nullptr;
MenuMediaLayer* g_geodeMediaLayer = nullptr;
ListenerHandle g_geodeBackgroundListener;
ListenerHandle* g_geodeSettingListener = nullptr;
bool g_requestingGeodeFallback = false;

using EclipseLabel = eclipse::components::Label;
std::vector<std::filesystem::path> g_eclipseVideos;
std::vector<std::filesystem::path> g_eclipseMp3s;
std::vector<EclipseLabel> g_eclipseVideoSlotLabels;
std::vector<EclipseLabel> g_eclipseMp3SlotLabels;
std::optional<EclipseLabel> g_eclipseVideoSelectionLabel;
std::optional<EclipseLabel> g_eclipseVideoPageLabel;
std::optional<EclipseLabel> g_eclipseVideoStatusLabel;
std::optional<EclipseLabel> g_eclipseMp3SelectionLabel;
std::optional<EclipseLabel> g_eclipseMp3PageLabel;
std::size_t g_eclipseVideoPage = 0;
std::size_t g_eclipseMp3Page = 0;
std::string g_eclipseVideoStatus = "Aucune vidéo sélectionnée; fond Geometry Dash normal.";
bool g_eclipseTabRegistered = false;

void updateEclipseMediaLabels();
void refreshEclipseMediaLists();
void setEclipseVideoStatus(std::string status);

void playMenuMusic(FMODAudioEngine* audioEngine, std::string const& path, bool loop, float fadeIn, int channel) {
    if (!audioEngine) return;
#if VWB_GEODE_MAJOR >= 6
    audioEngine->playMusic(path, loop, fadeIn, channel);
#else
    audioEngine->playMusic(gd::string(path.c_str()), loop, fadeIn, channel);
#endif
}

WorkbenchPaths getPaths() {
    const auto root = vwb::compat::getModConfigDir();
    const auto media = root / "media";
    return {
        root,
        root / "texture-pack",
        media,
        media / "videos",
        media / "mp3",
        media / "audio-cache",
    };
}

bool ensureFolders() {
    const auto paths = getPaths();
    std::error_code ec;
    for (auto const& folder : {paths.texturePack, paths.media, paths.videos, paths.mp3s, paths.audioCache}) {
        ec.clear();
        std::filesystem::create_directories(folder, ec);
        if (ec) {
            log::error("Could not create folder {}: {}", vwb::compat::pathToUtf8(folder), ec.message());
            return false;
        }
    }

    const auto note = paths.texturePack / "README.txt";
    ec.clear();
    if (!std::filesystem::exists(note, ec) && !ec) {
        std::ofstream out(note, std::ios::binary);
        if (out) out << kTextureFolderNote;
    }
    return true;
}

void mountTextureOverrides() {
    if (!Mod::get()->getSettingValue<bool>("texture-overrides")) {
        log::info("Local texture overrides are disabled.");
        return;
    }
    if (!ensureFolders()) return;

    auto* fileUtils = cocos2d::CCFileUtils::sharedFileUtils();
    if (!fileUtils) {
        log::warn("CCFileUtils is not ready; local texture overrides were not mounted.");
        return;
    }

    const auto paths = getPaths();
    cocos2d::CCTexturePack pack;
    pack.m_id = kTexturePackId;
    pack.m_paths.push_back(vwb::compat::pathToUtf8(paths.texturePack));
    fileUtils->addTexturePack(pack);
    fileUtils->purgeCachedEntries();
    log::info("Mounted local texture folder: {}", vwb::compat::pathToUtf8(paths.texturePack));
}

std::vector<std::filesystem::path> listFiles(std::filesystem::path const& folder, std::string_view extension) {
    std::vector<std::filesystem::path> files;
    std::error_code ec;
    std::filesystem::directory_iterator it(
        folder,
        std::filesystem::directory_options::skip_permission_denied,
        ec
    );
    if (ec) return files;

    const auto end = std::filesystem::directory_iterator();
    for (; it != end; it.increment(ec)) {
        if (ec) {
            ec.clear();
            continue;
        }
        std::error_code typeError;
        if (!it->is_regular_file(typeError) || typeError) continue;
        const auto ext = utils::string::toLower(vwb::compat::pathToUtf8(it->path().extension()));
        if (ext == extension) files.push_back(it->path());
    }

    std::sort(files.begin(), files.end(), [](auto const& a, auto const& b) {
        return vwb::compat::pathToUtf8(a.filename()) < vwb::compat::pathToUtf8(b.filename());
    });
    return files;
}

std::filesystem::path selectedFile(std::string_view savedKey, std::filesystem::path const& folder) {
    const auto savedName = Mod::get()->getSavedValue<std::string>(savedKey, "");
    if (savedName.empty()) return {};

    // Only filenames are persisted. This prevents a corrupted setting from escaping the mod folder.
    auto filename = vwb::compat::pathFromUtf8(savedName);
    if (filename.empty() || filename.has_parent_path() || filename.filename() != filename) return {};

    auto candidate = folder / filename;
    std::error_code ec;
    return std::filesystem::is_regular_file(candidate, ec) && !ec ? candidate : std::filesystem::path{};
}

std::filesystem::path selectedVideoFile(WorkbenchPaths const& paths) {
    return selectedFile("selected-video", paths.videos);
}

std::filesystem::path selectedMp3File(WorkbenchPaths const& paths) {
    return selectedFile("selected-mp3", paths.mp3s);
}


std::string compactMediaName(std::filesystem::path const& path, std::size_t maxBytes = 48) {
    auto name = vwb::compat::pathToUtf8(path.filename());
    if (name.size() > maxBytes && maxBytes > 3) {
        name = name.substr(0, maxBytes - 3) + "...";
    }
    return name;
}

std::size_t mediaPageCount(std::size_t count) {
    return std::max<std::size_t>(1, (count + kEclipseFilesPerPage - 1) / kEclipseFilesPerPage);
}

void updateEclipseMediaLabels() {
    const auto videoPages = mediaPageCount(g_eclipseVideos.size());
    const auto mp3Pages = mediaPageCount(g_eclipseMp3s.size());
    g_eclipseVideoPage = std::min(g_eclipseVideoPage, videoPages - 1);
    g_eclipseMp3Page = std::min(g_eclipseMp3Page, mp3Pages - 1);

    const auto savedVideo = Mod::get()->getSavedValue<std::string>("selected-video", "");
    const auto currentVideo = selectedVideoFile(getPaths());
    if (g_eclipseVideoSelectionLabel) {
        if (savedVideo.empty()) {
            g_eclipseVideoSelectionLabel->setText("Vidéo sélectionnée : fond Geometry Dash normal");
        } else if (currentVideo.empty()) {
            g_eclipseVideoSelectionLabel->setText("Vidéo sélectionnée : fichier introuvable - " + savedVideo);
        } else {
            g_eclipseVideoSelectionLabel->setText("Vidéo sélectionnée : " + compactMediaName(currentVideo));
        }
    }
    if (g_eclipseVideoPageLabel) {
        g_eclipseVideoPageLabel->setText(
            "Vidéos - page " + std::to_string(g_eclipseVideoPage + 1) + "/" +
            std::to_string(videoPages) + " - " + std::to_string(g_eclipseVideos.size()) + " MP4"
        );
    }
    for (std::size_t slot = 0; slot < g_eclipseVideoSlotLabels.size(); ++slot) {
        const auto index = g_eclipseVideoPage * kEclipseFilesPerPage + slot;
        std::string text = "Vidéo " + std::to_string(slot + 1) + " : ";
        if (index < g_eclipseVideos.size()) {
            const auto filename = vwb::compat::pathToUtf8(g_eclipseVideos[index].filename());
            text += filename == savedVideo ? "> " : "  ";
            text += compactMediaName(g_eclipseVideos[index], 44);
        } else {
            text += "(vide)";
        }
        g_eclipseVideoSlotLabels[slot].setText(std::move(text));
    }

    const auto savedMp3 = Mod::get()->getSavedValue<std::string>("selected-mp3", "");
    const auto currentMp3 = selectedMp3File(getPaths());
    if (g_eclipseMp3SelectionLabel) {
        if (savedMp3.empty()) {
            g_eclipseMp3SelectionLabel->setText("MP3 sélectionné : aucun");
        } else if (currentMp3.empty()) {
            g_eclipseMp3SelectionLabel->setText("MP3 sélectionné : fichier introuvable - " + savedMp3);
        } else {
            g_eclipseMp3SelectionLabel->setText("MP3 sélectionné : " + compactMediaName(currentMp3));
        }
    }
    if (g_eclipseMp3PageLabel) {
        g_eclipseMp3PageLabel->setText(
            "Fichiers MP3 - page " + std::to_string(g_eclipseMp3Page + 1) + "/" +
            std::to_string(mp3Pages) + " - " + std::to_string(g_eclipseMp3s.size()) + " fichiers"
        );
    }
    for (std::size_t slot = 0; slot < g_eclipseMp3SlotLabels.size(); ++slot) {
        const auto index = g_eclipseMp3Page * kEclipseFilesPerPage + slot;
        std::string text = "MP3 " + std::to_string(slot + 1) + " : ";
        if (index < g_eclipseMp3s.size()) {
            const auto filename = vwb::compat::pathToUtf8(g_eclipseMp3s[index].filename());
            text += filename == savedMp3 ? "> " : "  ";
            text += compactMediaName(g_eclipseMp3s[index], 44);
        } else {
            text += "(vide)";
        }
        g_eclipseMp3SlotLabels[slot].setText(std::move(text));
    }
    if (g_eclipseVideoStatusLabel) {
        g_eclipseVideoStatusLabel->setText("État vidéo : " + g_eclipseVideoStatus);
    }
}

void refreshEclipseMediaLists() {
    ensureFolders();
    const auto paths = getPaths();
    g_eclipseVideos = listFiles(paths.videos, ".mp4");
    g_eclipseMp3s = listFiles(paths.mp3s, ".mp3");
    updateEclipseMediaLabels();
    log::info("Eclipse media lists refreshed: {} MP4, {} MP3.", g_eclipseVideos.size(), g_eclipseMp3s.size());
}

void setEclipseVideoStatus(std::string status) {
    g_eclipseVideoStatus = std::move(status);
    if (g_eclipseVideoStatusLabel) {
        g_eclipseVideoStatusLabel->setText("État vidéo : " + g_eclipseVideoStatus);
    }
}

std::filesystem::path audioCachePath(std::filesystem::path const& videoFile, WorkbenchPaths const& paths) {
    const auto source = vwb::compat::pathToUtf8(videoFile);
    std::uint64_t hash = 14695981039346656037ull;
    for (unsigned char c : source) {
        hash ^= c;
        hash *= 1099511628211ull;
    }
    std::ostringstream name;
    name << "mp4-audio-" << std::hex << std::setw(16) << std::setfill('0') << hash << ".wav";
    return paths.audioCache / name.str();
}

bool isFreshAudioCache(std::filesystem::path const& cache, std::filesystem::path const& source) {
    std::error_code ecCache;
    if (!std::filesystem::is_regular_file(cache, ecCache) || ecCache) return false;
    const auto bytes = std::filesystem::file_size(cache, ecCache);
    if (ecCache || bytes <= 44) return false;

    std::error_code ecCacheTime;
    std::error_code ecSourceTime;
    const auto cacheTime = std::filesystem::last_write_time(cache, ecCacheTime);
    const auto sourceTime = std::filesystem::last_write_time(source, ecSourceTime);
    return !ecCacheTime && !ecSourceTime && cacheTime >= sourceTime;
}

bool writeFrameDiagnosticBmp(std::filesystem::path const& path, VideoFrameRGBA const& frame) {
    const auto requiredBytes = static_cast<std::uint64_t>(frame.width) * frame.height * 4;
    if (frame.width == 0 || frame.height == 0 || frame.pixels.size() < requiredBytes) return false;

    const std::uint64_t rowBytes = static_cast<std::uint64_t>(frame.width) * 3;
    const std::uint64_t paddedRowBytes = (rowBytes + 3) & ~std::uint64_t(3);
    const std::uint64_t imageBytes = paddedRowBytes * frame.height;
    const std::uint64_t fileBytes = 54 + imageBytes;
    if (fileBytes > std::numeric_limits<std::uint32_t>::max() ||
        frame.width > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()) ||
        frame.height > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max())) {
        return false;
    }

    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    if (!output) return false;
    const auto writeLittleEndian = [&output](std::uint32_t value, unsigned byteCount) {
        for (unsigned i = 0; i < byteCount; ++i) {
            output.put(static_cast<char>((value >> (i * 8)) & 0xff));
        }
    };

    output.put('B');
    output.put('M');
    writeLittleEndian(static_cast<std::uint32_t>(fileBytes), 4);
    writeLittleEndian(0, 4);
    writeLittleEndian(54, 4);
    writeLittleEndian(40, 4);
    writeLittleEndian(frame.width, 4);
    // A negative BMP height marks top-down rows; reverse the decoder's Cocos upload order
    // so this diagnostic image can be compared upright with the source MP4.
    writeLittleEndian(static_cast<std::uint32_t>(-static_cast<std::int32_t>(frame.height)), 4);
    writeLittleEndian(1, 2);
    writeLittleEndian(24, 2);
    writeLittleEndian(0, 4);
    writeLittleEndian(static_cast<std::uint32_t>(imageBytes), 4);
    writeLittleEndian(2835, 4);
    writeLittleEndian(2835, 4);
    writeLittleEndian(0, 4);
    writeLittleEndian(0, 4);

    std::vector<char> row(static_cast<std::size_t>(paddedRowBytes), 0);
    for (std::uint32_t y = 0; y < frame.height; ++y) {
        const auto sourceY = frame.height - 1 - y;
        const auto* source = frame.pixels.data() + static_cast<std::size_t>(sourceY) * frame.width * 4;
        for (std::uint32_t x = 0; x < frame.width; ++x) {
            const auto sourceOffset = static_cast<std::size_t>(x) * 4;
            const auto destinationOffset = static_cast<std::size_t>(x) * 3;
            row[destinationOffset + 0] = static_cast<char>(source[sourceOffset + 2]);
            row[destinationOffset + 1] = static_cast<char>(source[sourceOffset + 1]);
            row[destinationOffset + 2] = static_cast<char>(source[sourceOffset + 0]);
        }
        output.write(row.data(), static_cast<std::streamsize>(row.size()));
    }
    return output.good();
}

class SharedAudioPlayback final : public cocos2d::CCObject {
public:
    static SharedAudioPlayback& get() {
        static auto* instance = new SharedAudioPlayback();
        return *instance;
    }

    void claim(cocos2d::CCObject* client) {
        cancelIdleStop();
        m_activeClient = client;
    }

    void release(cocos2d::CCObject* client) {
        if (m_activeClient != client) return;
        m_activeClient = nullptr;
        auto* director = cocos2d::CCDirector::sharedDirector();
        auto* scheduler = director ? director->getScheduler() : nullptr;
        if (!scheduler) {
            stopOwnedState(false);
            return;
        }
        scheduler->unscheduleSelector(schedule_selector(SharedAudioPlayback::onIdleStop), this);
        scheduler->scheduleSelector(
            schedule_selector(SharedAudioPlayback::onIdleStop),
            this,
            0.f,
            0,
            0.75f,
            false
        );
    }

    void updateSelection(
        cocos2d::CCObject* client,
        std::filesystem::path const& video,
        WorkbenchPaths const& paths,
        bool useMp3Override
    ) {
        if (client != m_activeClient) return;

        const auto mp3 = useMp3Override ? selectedMp3File(paths) : std::filesystem::path{};
        if (!mp3.empty()) {
            beginMp3(mp3);
        } else if (video.empty()) {
            returnToMenuLoop();
        } else {
            beginVideo(video, paths);
        }
    }

    // True means audio extraction completed: restart the current video at frame one
    // so its soundtrack and image begin together.
    bool poll(cocos2d::CCObject* client, std::filesystem::path const& activeVideo) {
        if (client != m_activeClient || !m_audioDecoder || !m_audioDecoder->isFinished()) return false;

        const auto error = m_audioDecoder->getError();
        const auto decodedVideo = m_audioDecodeVideo;
        m_audioDecoder->stop();
        m_audioDecoder.reset();
        m_audioDecodeVideo.clear();

        const auto key = videoKey(decodedVideo);
        if (decodedVideo != activeVideo || m_requestedAudioKey != key) return false;
        if (!error.empty()) {
            if (error != "The selected MP4 has no readable audio stream." &&
                error != "No audio samples were found in the selected MP4.") {
                log::warn("MP4 audio: {}", error);
            }
            m_requestedAudioKey.clear();
            return false;
        }

        const auto cache = audioCachePath(decodedVideo, getPaths());
        if (!isFreshAudioCache(cache, decodedVideo)) {
            m_requestedAudioKey.clear();
            return false;
        }
        m_pendingAudioFile = cache;
        m_pendingAudioVideo = decodedVideo;
        m_pendingAudioKey = key;
        return true;
    }

    void onVideoFrame(cocos2d::CCObject* client, std::filesystem::path const& video) {
        if (client != m_activeClient || m_pendingAudioFile.empty() || m_pendingAudioVideo != video) return;
        if (m_pendingAudioKey != videoKey(video) || m_requestedAudioKey != m_pendingAudioKey) return;
        const auto file = m_pendingAudioFile;
        const auto key = m_pendingAudioKey;
        clearPendingAudio();
        playOwnedAudio(file, key);
    }

    void onVideoError(cocos2d::CCObject* client, std::filesystem::path const& video) {
        const auto key = videoKey(video);
        if (client != m_activeClient || m_requestedAudioKey != key) return;
        stopAudioDecoder();
        clearPendingAudio();
        m_requestedAudioKey.clear();
        if (m_audioStarted && m_currentAudioKey == key) {
            stopOwnedAudio();
            playMenuLoop();
        }
    }

    void stopNowIfIdle() {
        if (m_activeClient) return;
        cancelIdleStop();
        stopOwnedState(false);
    }

private:
    static std::string videoKey(std::filesystem::path const& file) {
        return "mp4:" + vwb::compat::pathToUtf8(file);
    }

    static std::string mp3Key(std::filesystem::path const& file) {
        return "mp3:" + vwb::compat::pathToUtf8(file);
    }

    void beginMp3(std::filesystem::path const& file) {
        const auto key = mp3Key(file);
        if (m_audioStarted && m_currentAudioKey == key) {
            m_requestedAudioKey = key;
            return;
        }
        stopAudioDecoder();
        clearPendingAudio();
        if (m_audioStarted) stopOwnedAudio();
        m_requestedAudioKey = key;
        playOwnedAudio(file, key);
    }

    void beginVideo(std::filesystem::path const& video, WorkbenchPaths const& paths) {
        const auto key = videoKey(video);
        if (m_requestedAudioKey == key) {
            if (m_audioStarted && m_currentAudioKey == key) return;
            if (m_audioDecoder && m_audioDecodeVideo == video) return;
            if (!m_pendingAudioFile.empty() && m_pendingAudioVideo == video) return;
        }

        const bool hadOwnedAudio = m_audioStarted;
        stopAudioDecoder();
        clearPendingAudio();
        if (m_audioStarted) stopOwnedAudio();
        if (hadOwnedAudio) playMenuLoop();

        m_requestedAudioKey = key;
        const auto cache = audioCachePath(video, paths);
        if (isFreshAudioCache(cache, video)) {
            m_pendingAudioFile = cache;
            m_pendingAudioVideo = video;
            m_pendingAudioKey = key;
            return;
        }

        m_audioDecodeVideo = video;
        m_audioDecoder = createAudioDecoder();
        if (!m_audioDecoder || !m_audioDecoder->start(video, cache)) {
            log::warn("Could not start the MP4 audio decoder.");
            m_audioDecoder.reset();
            m_audioDecodeVideo.clear();
            m_requestedAudioKey.clear();
        }
    }

    void returnToMenuLoop() {
        const bool hadOwnedAudio = m_audioStarted;
        stopAudioDecoder();
        clearPendingAudio();
        m_requestedAudioKey.clear();
        if (m_audioStarted) stopOwnedAudio();
        if (hadOwnedAudio) playMenuLoop();
    }

    void playOwnedAudio(std::filesystem::path const& file, std::string const& key) {
        auto* audioEngine = FMODAudioEngine::sharedEngine();
        if (!audioEngine) return;
        const auto path = vwb::compat::pathToUtf8(file);
        playMenuMusic(audioEngine, path, true, 0.25f, 0);
        m_audioStarted = true;
        m_currentAudioKey = key;
        log::info("Playing shared menu audio: {}", path);
    }

    void playMenuLoop() {
        if (auto* audioEngine = FMODAudioEngine::sharedEngine()) {
            playMenuMusic(audioEngine, "menuLoop.mp3", true, 0.25f, 0);
        }
    }

    void stopOwnedAudio() {
        if (m_audioStarted) {
            if (auto* audioEngine = FMODAudioEngine::sharedEngine()) {
                // stopMusic(int) has no iOS binding for GD 2.2091; the playback was
                // started on channel 0, so stop that channel through the cross-target API.
                audioEngine->stopChannel(0);
            }
            m_audioStarted = false;
        }
        m_currentAudioKey.clear();
    }

    void stopAudioDecoder() {
        if (m_audioDecoder) {
            m_audioDecoder->stop();
            m_audioDecoder.reset();
        }
        m_audioDecodeVideo.clear();
    }

    void clearPendingAudio() {
        m_pendingAudioFile.clear();
        m_pendingAudioVideo.clear();
        m_pendingAudioKey.clear();
    }

    void stopOwnedState(bool restoreMenuLoop) {
        const bool hadOwnedAudio = m_audioStarted;
        stopAudioDecoder();
        clearPendingAudio();
        m_requestedAudioKey.clear();
        if (m_audioStarted) stopOwnedAudio();
        if (restoreMenuLoop && hadOwnedAudio) playMenuLoop();
    }

    void cancelIdleStop() {
        auto* director = cocos2d::CCDirector::sharedDirector();
        if (auto* scheduler = director ? director->getScheduler() : nullptr) {
            scheduler->unscheduleSelector(schedule_selector(SharedAudioPlayback::onIdleStop), this);
        }
    }

    void onIdleStop(float) {
        if (!m_activeClient) stopOwnedState(true);
    }

    cocos2d::CCObject* m_activeClient = nullptr;
    std::unique_ptr<AudioDecoder> m_audioDecoder;
    std::filesystem::path m_audioDecodeVideo;
    std::filesystem::path m_pendingAudioFile;
    std::filesystem::path m_pendingAudioVideo;
    std::string m_pendingAudioKey;
    std::string m_requestedAudioKey;
    std::string m_currentAudioKey;
    bool m_audioStarted = false;
};

class MenuMediaLayer final : public cocos2d::CCLayer {
public:
    static MenuMediaLayer* create(
        cocos2d::CCNode* fallbackBackground,
        WorkbenchPaths paths,
        TintGroup tintGroup
    ) {
        auto* layer = new MenuMediaLayer();
        if (layer && layer->initWithPaths(fallbackBackground, std::move(paths), tintGroup)) {
            layer->autorelease();
            return layer;
        }
        CC_SAFE_DELETE(layer);
        return nullptr;
    }

    ~MenuMediaLayer() override {
        stopPlayback();
        releaseFallbackBackground();
    }

    void update(float dt) override {
        if (!m_playbackActive) return;

        if (m_videoDecoder && !m_videoFrameReceived && !m_videoErrorReported) {
            m_videoWaitSeconds += dt;
            if (m_videoWaitSeconds >= 5.f && !m_videoWaitWarningReported) {
                m_videoWaitWarningReported = true;
                log::warn("Menu video: the decoder has not produced a frame after 5 seconds.");
                setEclipseVideoStatus("Aucune image après 5 s; vérifie le journal Geode.");
            }
        }

        if (m_videoDecoder) {
            VideoFrameRGBA frame;
            if (m_videoDecoder->takeLatest(frame)) {
                m_videoFrameReceived = true;
                showFrame(frame);
                SharedAudioPlayback::get().onVideoFrame(this, m_videoFile);
            }

            const auto error = m_videoDecoder->getError();
            if (!error.empty() && !m_videoErrorReported) {
                log::warn("Menu video: {}", error);
                setEclipseVideoStatus("Échec du décodage : " + error);
                m_videoErrorReported = true;
                if (m_fallbackBackground) m_fallbackBackground->setVisible(true);
                if (m_sprite) m_sprite->setVisible(false);
                if (m_tintLayer) m_tintLayer->setVisible(false);
                SharedAudioPlayback::get().onVideoError(this, m_videoFile);
                m_videoDecoder->stop();
                m_videoDecoder.reset();
            } else if (m_videoDecoder && m_videoDecoder->isFinished() && !m_videoRepeat) {
                advanceToNextVideo();
            }
        }

        // The soundtrack manager survives scene replacement. When extraction finishes,
        // restart this scene's video so audio and picture begin on the same frame.
        if (SharedAudioPlayback::get().poll(this, m_videoFile) && !m_videoFile.empty()) {
            stopVideoDecoder();
            startVideoDecoder();
        }
    }

    void onEnter() override {
        cocos2d::CCLayer::onEnter();
        if (m_tintGroup == TintGroup::GeodeMods &&
            !Mod::get()->getSettingValue<bool>("geode-mod-background")) {
            if (m_fallbackBackground) m_fallbackBackground->setVisible(true);
            if (m_tintLayer) m_tintLayer->setVisible(false);
            SharedAudioPlayback::get().stopNowIfIdle();
            return;
        }
        resumePlayback();
    }

    void onExit() override {
        stopPlayback();
        releaseFallbackBackground();
        if (g_geodeMediaLayer == this) g_geodeMediaLayer = nullptr;
        cocos2d::CCLayer::onExit();
    }

    void reloadAll() {
        reloadVideo();
        reloadAudio();
    }

    void reloadVideo() {
        stopVideoDecoder();
        m_videoFile = selectedVideoFile(m_paths);
        m_videoRepeat = Mod::get()->getSavedValue<bool>("video-repeat", true);
        m_videoErrorReported = false;
        m_videoFrameReported = false;
        m_videoRenderErrorReported = false;
        m_videoWaitWarningReported = false;
        m_videoTransformReported = false;
        m_videoDumpReported = false;
        m_videoWaitSeconds = 0.f;
        if (m_sprite) m_sprite->setVisible(false);
        if (m_tintLayer) m_tintLayer->setVisible(false);
        if (m_fallbackBackground) m_fallbackBackground->setVisible(true);
        if (m_videoFile.empty()) {
            log::info("Menu video cleared; using the normal Geometry Dash background.");
            setEclipseVideoStatus("Aucune vidéo sélectionnée; fond Geometry Dash normal.");
            return;
        }

        log::info("Selected menu video: {}", vwb::compat::pathToUtf8(m_videoFile));
        setEclipseVideoStatus("Ouverture de " + compactMediaName(m_videoFile) + "; attente de la première image.");
        startVideoDecoder();
    }

    void reloadAudio() {
        if (!m_playbackActive) return;
        SharedAudioPlayback::get().updateSelection(
            this,
            m_videoFile,
            m_paths,
            hasActiveMp3Override()
        );
    }

    void resumePlayback() {
        if (m_playbackActive) return;
        m_playbackActive = true;
        SharedAudioPlayback::get().claim(this);
        g_activeMediaLayer = this;
        if (m_tintGroup == TintGroup::GeodeMods) g_geodeMediaLayer = this;
        reloadAll();
    }

    void suspendPlayback() {
        if (m_fallbackBackground) m_fallbackBackground->setVisible(true);
        stopVideoDecoder();
        if (m_sprite) m_sprite->setVisible(false);
        if (m_tintLayer) m_tintLayer->setVisible(false);
        if (m_playbackActive) {
            m_playbackActive = false;
            SharedAudioPlayback::get().release(this);
        }
        if (g_activeMediaLayer == this) {
            g_activeMediaLayer = nullptr;
            setEclipseVideoStatus("Arrêté; aucune couche média active.");
        }
    }

    void setGeodeBackgroundEnabled(bool enabled) {
        if (m_tintGroup != TintGroup::GeodeMods) return;
        if (enabled) {
            if (isRunning()) resumePlayback();
        } else {
            suspendPlayback();
            SharedAudioPlayback::get().stopNowIfIdle();
        }
    }

    void stopPlayback() {
        suspendPlayback();
        if (g_geodeMediaLayer == this) g_geodeMediaLayer = nullptr;
    }

private:
    void releaseFallbackBackground() {
        if (m_fallbackBackground) {
            m_fallbackBackground->release();
            m_fallbackBackground = nullptr;
        }
    }

    bool initWithPaths(cocos2d::CCNode* fallbackBackground, WorkbenchPaths paths, TintGroup tintGroup) {
        if (!cocos2d::CCLayer::init()) return false;
        m_fallbackBackground = fallbackBackground;
        if (m_fallbackBackground) m_fallbackBackground->retain();
        m_paths = std::move(paths);
        m_tintGroup = tintGroup;

        const auto winSize = cocos2d::CCDirector::sharedDirector()->getWinSize();
        setContentSize(winSize);
        setAnchorPoint({0.f, 0.f});
        setPosition({0.f, 0.f});

        // NodeProvidingEvent returns an unattached native Geode background. Keep it nested here
        // so the video/tint can hide it and restore it dynamically without losing the theme.
        if (m_fallbackBackground && !m_fallbackBackground->getParent()) {
            addChild(m_fallbackBackground, -10);
        }
        ensureFolders();
        m_videoFile = selectedVideoFile(m_paths);
        m_videoRepeat = Mod::get()->getSavedValue<bool>("video-repeat", true);
        createTintLayer(winSize);
        if (m_tintGroup == TintGroup::GeodeMods) g_geodeMediaLayer = this;
        scheduleUpdate();
        return true;
    }

    void stopVideoDecoder() {
        if (m_videoDecoder) {
            m_videoDecoder->stop();
            m_videoDecoder.reset();
        }
    }

    void createTintLayer(cocos2d::CCSize const& winSize) {
        cocos2d::ccColor4B tint{};
        switch (m_tintGroup) {
            case TintGroup::TileHub: tint = {37, 136, 255, 31}; break;          // #2588FF / 12%
            case TintGroup::LocalLibrary: tint = {38, 198, 218, 31}; break;    // #26C6DA / 12%
            case TintGroup::OnlineDiscovery: tint = {91, 110, 255, 26}; break; // #5B6EFF / 10%
            case TintGroup::GeodeMods: tint = {170, 115, 216, 26}; break;      // #AA73D8 / 10%
            case TintGroup::None: return;
        }
        m_tintLayer = cocos2d::CCLayerColor::create(tint, winSize.width, winSize.height);
        if (!m_tintLayer) return;
        m_tintLayer->setAnchorPoint({0.f, 0.f});
        m_tintLayer->setPosition({0.f, 0.f});
        m_tintLayer->setVisible(false);
        // The video sprite is z=-1; this translucent layer at z=0 remains under screen UI.
        addChild(m_tintLayer, 0);
    }

    bool hasActiveMp3Override() const {
        return Mod::get()->getSavedValue<bool>("use-mp3-override", false) &&
               !selectedMp3File(m_paths).empty();
    }

    void startVideoDecoder() {
        if (!m_playbackActive || m_videoFile.empty()) return;
        if (m_videoDecoder) {
            m_videoDecoder->stop();
            m_videoDecoder.reset();
        }
        m_videoWaitSeconds = 0.f;
        m_videoWaitWarningReported = false;
        m_videoFrameReceived = false;
        m_videoFrameReported = false;
        m_videoRenderErrorReported = false;
        setEclipseVideoStatus("Décodage de " + compactMediaName(m_videoFile) + " avec le backend média de la plateforme.");
        m_videoDecoder = createVideoDecoder();
        if (!m_videoDecoder) {
            log::info("No native video decoder is available for this platform; keeping the vanilla background.");
            setEclipseVideoStatus("Le décodeur vidéo n’est pas disponible sur cette cible.");
            return;
        }
        if (!m_videoDecoder->start(m_videoFile, m_videoRepeat)) {
            log::warn("Could not start the selected menu video: {}", m_videoDecoder->getError());
            setEclipseVideoStatus("Impossible de démarrer le décodeur vidéo.");
            m_videoDecoder.reset();
        }
    }

    void advanceToNextVideo() {
        const auto videos = listFiles(m_paths.videos, ".mp4");
        if (videos.empty()) {
            Mod::get()->setSavedValue("selected-video", std::string{});
            refreshEclipseMediaLists();
            reloadAll();
            return;
        }

        const auto currentName = vwb::compat::pathToUtf8(m_videoFile.filename());
        auto current = std::find_if(videos.begin(), videos.end(), [&](auto const& file) {
            return vwb::compat::pathToUtf8(file.filename()) == currentName;
        });
        std::size_t index = 0;
        if (current != videos.end()) {
            index = (static_cast<std::size_t>(std::distance(videos.begin(), current)) + 1) % videos.size();
        }
        Mod::get()->setSavedValue("selected-video", vwb::compat::pathToUtf8(videos[index].filename()));
        refreshEclipseMediaLists();
        reloadAll();
    }

    void showFrame(VideoFrameRGBA const& frame) {
        const auto requiredBytes = static_cast<std::uint64_t>(frame.width) * frame.height * 4;
        if (frame.width == 0 || frame.height == 0 || frame.pixels.size() < requiredBytes) {
            if (!m_videoRenderErrorReported) {
                log::error("Menu video: the decoder returned an incomplete or empty RGBA frame.");
                setEclipseVideoStatus("Image décodée invalide ou incomplète.");
                m_videoRenderErrorReported = true;
            }
            if (m_fallbackBackground) m_fallbackBackground->setVisible(true);
            if (m_tintLayer) m_tintLayer->setVisible(false);
            return;
        }

        if (!m_videoDumpReported) {
            const auto dumpPath = m_paths.media / "menu-video-decoded-first-frame.bmp";
            if (writeFrameDiagnosticBmp(dumpPath, frame)) {
                log::info("Saved upright decoded-video diagnostic frame: {}.", vwb::compat::pathToUtf8(dumpPath));
            } else {
                log::warn("Could not save decoded-video diagnostic frame: {}.", vwb::compat::pathToUtf8(dumpPath));
            }
            m_videoDumpReported = true;
        }

        auto* texture = new cocos2d::CCTexture2D();
        const auto inputContentSize = cocos2d::CCSize(
            static_cast<float>(frame.width),
            static_cast<float>(frame.height)
        );
        if (!texture->initWithData(
                frame.pixels.data(),
                kCCTexture2DPixelFormat_RGBA8888,
                frame.width,
                frame.height,
                inputContentSize)) {
            texture->release();
            if (!m_videoRenderErrorReported) {
                log::error("Menu video: Cocos could not create an RGBA8888 frame texture.");
                setEclipseVideoStatus("Cocos n’a pas pu créer la texture de l’image.");
                m_videoRenderErrorReported = true;
            }
            return;
        }

        const auto textureContentSize = texture->getContentSize();
        const auto texturePixelsWide = texture->getPixelsWide();
        const auto texturePixelsHigh = texture->getPixelsHigh();
        const auto textureMaxS = texture->getMaxS();
        const auto textureMaxT = texture->getMaxT();
        if (!m_sprite) {
            m_sprite = cocos2d::CCSprite::createWithTexture(texture);
            if (!m_sprite) {
                texture->release();
                if (!m_videoRenderErrorReported) {
                    log::error("Menu video: Cocos could not create the background sprite.");
                    setEclipseVideoStatus("Cocos n’a pas pu créer le sprite d’arrière-plan.");
                    m_videoRenderErrorReported = true;
                }
                return;
            }
            addChild(m_sprite, -1);
        } else {
            m_sprite->setTexture(texture); // CCSprite retains the new texture and releases the previous one.
        }
        // CCSprite texture rectangles are expressed in the texture's content units, not assumed
        // to equal the raw pixel dimensions. Keep its actual local geometry tied to the texture.
        m_sprite->setTextureRect(CCRectMake(
            0.f,
            0.f,
            textureContentSize.width,
            textureContentSize.height
        ));
        texture->release(); // CCSprite owns the active texture from here on.
        m_sprite->setAnchorPoint({0.5f, 0.5f});
        // Preserve the currently verified upright orientation; only the sprite UVs are flipped.
        m_sprite->setFlipY(true);
        m_sprite->setVisible(true);
        if (m_tintLayer) m_tintLayer->setVisible(true);

        if (!m_videoFrameReported) {
            std::uint64_t frameHash = 14695981039346656037ull;
            for (std::uint8_t byte : frame.pixels) {
                frameHash ^= byte;
                frameHash *= 1099511628211ull;
            }
            const auto centerOffset = (
                static_cast<std::size_t>(frame.height / 2) * frame.width + frame.width / 2
            ) * 4;
            const auto lastOffset = (static_cast<std::size_t>(frame.height - 1) * frame.width + frame.width - 1) * 4;
            log::info(
                "Decoded RGBA frame: {}x{}, bytes={}, FNV64={}, first=({}, {}, {}, {}), center=({}, {}, {}, {}), last=({}, {}, {}, {}).",
                frame.width,
                frame.height,
                frame.pixels.size(),
                frameHash,
                static_cast<unsigned>(frame.pixels[0]),
                static_cast<unsigned>(frame.pixels[1]),
                static_cast<unsigned>(frame.pixels[2]),
                static_cast<unsigned>(frame.pixels[3]),
                static_cast<unsigned>(frame.pixels[centerOffset + 0]),
                static_cast<unsigned>(frame.pixels[centerOffset + 1]),
                static_cast<unsigned>(frame.pixels[centerOffset + 2]),
                static_cast<unsigned>(frame.pixels[centerOffset + 3]),
                static_cast<unsigned>(frame.pixels[lastOffset + 0]),
                static_cast<unsigned>(frame.pixels[lastOffset + 1]),
                static_cast<unsigned>(frame.pixels[lastOffset + 2]),
                static_cast<unsigned>(frame.pixels[lastOffset + 3])
            );
            log::info("Displayed first frame of menu video: {}.", vwb::compat::pathToUtf8(m_videoFile));
            setEclipseVideoStatus("Lecture : " + compactMediaName(m_videoFile));
            m_videoFrameReported = true;
        }

        auto* director = cocos2d::CCDirector::sharedDirector();
        const auto visibleOrigin = director->getVisibleOrigin();
        const auto visibleSize = director->getVisibleSize();
        const cocos2d::CCPoint visibleTopRight(
            visibleOrigin.x + visibleSize.width,
            visibleOrigin.y + visibleSize.height
        );
        const cocos2d::CCPoint visibleBottomRight(
            visibleOrigin.x + visibleSize.width,
            visibleOrigin.y
        );
        const cocos2d::CCPoint visibleTopLeft(
            visibleOrigin.x,
            visibleOrigin.y + visibleSize.height
        );

        // Convert all four visible-screen corners into this layer's local coordinates so parent
        // offsets/scales are measured rather than assumed to be zero.
        const auto localBottomLeft = convertToNodeSpace(visibleOrigin);
        const auto localTopRight = convertToNodeSpace(visibleTopRight);
        const auto localBottomRight = convertToNodeSpace(visibleBottomRight);
        const auto localTopLeft = convertToNodeSpace(visibleTopLeft);
        const float left = std::min({localBottomLeft.x, localTopRight.x, localBottomRight.x, localTopLeft.x});
        const float right = std::max({localBottomLeft.x, localTopRight.x, localBottomRight.x, localTopLeft.x});
        const float bottom = std::min({localBottomLeft.y, localTopRight.y, localBottomRight.y, localTopLeft.y});
        const float top = std::max({localBottomLeft.y, localTopRight.y, localBottomRight.y, localTopLeft.y});
        const float viewportWidth = right - left;
        const float viewportHeight = top - bottom;
        const auto viewportCenter = cocos2d::CCPoint((left + right) / 2.f, (bottom + top) / 2.f);
        const auto spriteContentSize = m_sprite->getContentSize();
        if (viewportWidth <= 0.f || viewportHeight <= 0.f ||
            spriteContentSize.width <= 0.f || spriteContentSize.height <= 0.f) {
            if (!m_videoRenderErrorReported) {
                log::error(
                    "Menu video: invalid layout sizes; visible-local={}x{}, sprite-content={}x{}.",
                    viewportWidth,
                    viewportHeight,
                    spriteContentSize.width,
                    spriteContentSize.height
                );
                setEclipseVideoStatus("Dimensions de rendu invalides; vérifie le journal Geode.");
                m_videoRenderErrorReported = true;
            }
            return;
        }

        // Use the sprite's measured local size (after Cocos texture/content scaling), not the
        // decoder's pixel count. Cover the visible viewport and center the resulting geometry.
        const float scaleX = viewportWidth / spriteContentSize.width;
        const float scaleY = viewportHeight / spriteContentSize.height;
        const float fitScale = std::max(scaleX, scaleY);
        m_sprite->setScale(fitScale);
        m_sprite->setPosition(viewportCenter);

        const auto layerSize = getContentSize();
        const auto layerPosition = getPosition();
        const auto layerAnchor = getAnchorPoint();
        const auto layerScaleX = getScaleX();
        const auto layerScaleY = getScaleY();
        const auto layerRotation = getRotation();
        auto* parent = getParent();
        const auto parentPosition = parent ? parent->getPosition() : cocos2d::CCPoint(0.f, 0.f);
        const auto parentSize = parent ? parent->getContentSize() : cocos2d::CCSize(0.f, 0.f);
        const auto parentScaleX = parent ? parent->getScaleX() : 1.f;
        const auto parentScaleY = parent ? parent->getScaleY() : 1.f;
        const auto parentRotation = parent ? parent->getRotation() : 0.f;
        const auto spriteRect = m_sprite->getTextureRect();
        const auto spriteAnchor = m_sprite->getAnchorPoint();
        const auto spritePosition = m_sprite->getPosition();
        const auto worldBottomLeft = m_sprite->convertToWorldSpace(cocos2d::CCPoint(0.f, 0.f));
        const auto worldTopRight = m_sprite->convertToWorldSpace(
            cocos2d::CCPoint(spriteContentSize.width, spriteContentSize.height)
        );

        if (!m_videoTransformReported) {
            log::info(
                "Video texture/sprite: decoded={}x{}, texture-pixels={}x{}, texture-content={}x{}, maxUV=({},{}), sprite-content={}x{}, rect={}x{}, scale={}, anchor=({},{}), local-pos=({},{}), world-corners=({},{}..{},{}).",
                frame.width,
                frame.height,
                texturePixelsWide,
                texturePixelsHigh,
                textureContentSize.width,
                textureContentSize.height,
                textureMaxS,
                textureMaxT,
                spriteContentSize.width,
                spriteContentSize.height,
                spriteRect.size.width,
                spriteRect.size.height,
                fitScale,
                spriteAnchor.x,
                spriteAnchor.y,
                spritePosition.x,
                spritePosition.y,
                worldBottomLeft.x,
                worldBottomLeft.y,
                worldTopRight.x,
                worldTopRight.y
            );
            log::info(
                "Video viewport/parents: visible-origin=({},{}), visible={}x{}, local-bounds=({},{}..{},{}), center=({},{}); layer-size={}x{}, pos=({},{}), anchor=({},{}), scale=({},{}), rotation={}; parent-size={}x{}, pos=({},{}), scale=({},{}), rotation={}; requested-scales=({},{}).",
                visibleOrigin.x,
                visibleOrigin.y,
                visibleSize.width,
                visibleSize.height,
                left,
                bottom,
                right,
                top,
                viewportCenter.x,
                viewportCenter.y,
                layerSize.width,
                layerSize.height,
                layerPosition.x,
                layerPosition.y,
                layerAnchor.x,
                layerAnchor.y,
                layerScaleX,
                layerScaleY,
                layerRotation,
                parentSize.width,
                parentSize.height,
                parentPosition.x,
                parentPosition.y,
                parentScaleX,
                parentScaleY,
                parentRotation,
                scaleX,
                scaleY
            );
            m_videoTransformReported = true;
        }
        if (m_fallbackBackground) m_fallbackBackground->setVisible(false);
    }

    cocos2d::CCNode* m_fallbackBackground = nullptr;
    cocos2d::CCSprite* m_sprite = nullptr;
    cocos2d::CCLayerColor* m_tintLayer = nullptr;
    WorkbenchPaths m_paths;
    std::filesystem::path m_videoFile;
    std::unique_ptr<VideoDecoder> m_videoDecoder;
    TintGroup m_tintGroup = TintGroup::None;
    bool m_videoRepeat = true;
    bool m_playbackActive = false;
    bool m_videoErrorReported = false;
    bool m_videoFrameReceived = false;
    bool m_videoFrameReported = false;
    bool m_videoRenderErrorReported = false;
    bool m_videoWaitWarningReported = false;
    bool m_videoTransformReported = false;
    bool m_videoDumpReported = false;
    float m_videoWaitSeconds = 0.f;
};

TintGroup tintGroupForLevelSearch(int searchType) {
    if (searchType == kSearchTypeMyLevels || searchType == kSearchTypeSavedLevels) {
        return TintGroup::LocalLibrary;
    }
    switch (searchType) {
        case kSearchTypeFeatured:
        case kSearchTypeMapPack:
        case kSearchTypeMapPackOnClick:
        case kSearchTypeTopListsLegacy:
        case kSearchTypeFeaturedGDW:
        case kSearchTypeFeaturedLite:
            return TintGroup::OnlineDiscovery;
        default:
            return TintGroup::None;
    }
}

void addGeometryBackground(cocos2d::CCLayer* host, int vanillaBackgroundZ, TintGroup tintGroup) {
    if (!host) return;
    cocos2d::CCNode* fallback = nullptr;
    if (auto* children = host->getChildren()) {
        for (unsigned int i = 0; i < children->count(); ++i) {
            auto* child = static_cast<cocos2d::CCNode*>(children->objectAtIndex(i));
            if (child && child->getZOrder() == vanillaBackgroundZ) {
                fallback = child;
                break;
            }
        }
    }
    if (!fallback) {
        log::warn("Could not find the vanilla background node at z-order {}.", vanillaBackgroundZ);
    }
    auto* mediaLayer = MenuMediaLayer::create(fallback, getPaths(), tintGroup);
    if (mediaLayer) {
        // The stock gradient is at -2 (or -3 for quick search); this goes just below it.
        host->addChild(mediaLayer, vanillaBackgroundZ - 1);
    }
}

void selectEclipseVideoSlot(std::size_t slot) {
    const auto index = g_eclipseVideoPage * kEclipseFilesPerPage + slot;
    if (index >= g_eclipseVideos.size()) {
        setEclipseVideoStatus("Aucun MP4 sur cette ligne; actualise la liste.");
        return;
    }

    const auto file = g_eclipseVideos[index];
    std::error_code ec;
    if (!std::filesystem::is_regular_file(file, ec) || ec) {
        refreshEclipseMediaLists();
        setEclipseVideoStatus("Le fichier a disparu; la liste a été actualisée.");
        return;
    }

    const auto name = vwb::compat::pathToUtf8(file.filename());
    Mod::get()->setSavedValue("selected-video", name);
    updateEclipseMediaLabels();
    if (g_activeMediaLayer) {
        g_activeMediaLayer->reloadAll();
    } else {
        setEclipseVideoStatus("Sélection enregistrée. Retourne au menu principal pour lancer la vidéo.");
    }
    log::info("Eclipse selected menu video: {}", vwb::compat::pathToUtf8(file));
}

void clearEclipseVideo() {
    Mod::get()->setSavedValue("selected-video", std::string{});
    updateEclipseMediaLabels();
    if (g_activeMediaLayer) g_activeMediaLayer->reloadAll();
    setEclipseVideoStatus("Fond Geometry Dash normal sélectionné.");
}

void selectEclipseMp3Slot(std::size_t slot) {
    const auto index = g_eclipseMp3Page * kEclipseFilesPerPage + slot;
    if (index >= g_eclipseMp3s.size()) return;

    const auto file = g_eclipseMp3s[index];
    std::error_code ec;
    if (!std::filesystem::is_regular_file(file, ec) || ec) {
        refreshEclipseMediaLists();
        return;
    }

    Mod::get()->setSavedValue("selected-mp3", vwb::compat::pathToUtf8(file.filename()));
    updateEclipseMediaLabels();
    if (Mod::get()->getSavedValue<bool>("use-mp3-override", false) && g_activeMediaLayer) {
        g_activeMediaLayer->reloadAudio();
    }
}

void clearEclipseMp3() {
    Mod::get()->setSavedValue("selected-mp3", std::string{});
    Mod::get()->setSavedValue("use-mp3-override", false);
    eclipse::config::set(kEclipseMp3ToggleId, false);
    updateEclipseMediaLabels();
    if (g_activeMediaLayer) g_activeMediaLayer->reloadAudio();
}

void openMediaFolder(std::filesystem::path const& folder, char const* description) {
    ensureFolders();
    if (!vwb::compat::openFolder(folder)) {
        log::warn("Could not open {} folder: {}", description, vwb::compat::pathToUtf8(folder));
    }
}

void registerEclipseWorkbenchTab() {
    if (g_eclipseTabRegistered) return;

    auto tab = eclipse::MenuTab::find("Video / MP3");
    tab.addLabel("Visual Workbench");
    tab.addLabel("Les commandes MP4 et MP3 sont ici, sans panneau séparé ni touche O.");
    tab.addButton("Ouvrir le dossier des vidéos MP4", [] {
        const auto paths = getPaths();
        openMediaFolder(paths.videos, "MP4");
    }).setDescription("Ouvre le dossier media/videos du mod.");
    tab.addButton("Ouvrir le dossier de musique MP3", [] {
        const auto paths = getPaths();
        openMediaFolder(paths.mp3s, "MP3");
    }).setDescription("Ouvre le dossier media/mp3 du mod.");
    tab.addButton("Actualiser les listes de médias", [] {
        refreshEclipseMediaLists();
    }).setDescription("Actualise les dossiers après l’ajout ou la suppression de fichiers.");

    g_eclipseVideoSelectionLabel = tab.addLabel("Vidéo sélectionnée : fond Geometry Dash normal");
    g_eclipseVideoStatusLabel = tab.addLabel("État vidéo : " + g_eclipseVideoStatus);
    g_eclipseVideoPageLabel = tab.addLabel("Vidéos - page 1/1 - 0 MP4");
    g_eclipseVideoSlotLabels.clear();
    g_eclipseVideoSlotLabels.reserve(kEclipseFilesPerPage);
    for (std::size_t slot = 0; slot < kEclipseFilesPerPage; ++slot) {
        g_eclipseVideoSlotLabels.push_back(tab.addLabel("Vidéo " + std::to_string(slot + 1) + " : (vide)"));
        tab.addButton("Sélectionner la vidéo " + std::to_string(slot + 1), [slot] {
            selectEclipseVideoSlot(slot);
        }).setDescription("Sélectionne le fichier MP4 indiqué sur la ligne au-dessus.");
    }
    tab.addButton("Page précédente (vidéos)", [] {
        if (g_eclipseVideoPage > 0) --g_eclipseVideoPage;
        updateEclipseMediaLabels();
    });
    tab.addButton("Page suivante (vidéos)", [] {
        if ((g_eclipseVideoPage + 1) * kEclipseFilesPerPage < g_eclipseVideos.size()) ++g_eclipseVideoPage;
        updateEclipseMediaLabels();
    });
    tab.addButton("Utiliser le fond Geometry Dash normal", [] {
        clearEclipseVideo();
    }).setDescription("Efface la sélection vidéo et restaure le fond normal du menu.");

    auto repeatToggle = tab.addToggle(kEclipseRepeatToggleId, "Répéter la vidéo sélectionnée", [](bool repeat) {
        Mod::get()->setSavedValue("video-repeat", repeat);
        if (g_activeMediaLayer) g_activeMediaLayer->reloadVideo();
    });
    repeatToggle.setDescription("Désactivé : passer au MP4 suivant à la fin de la vidéo.");
    eclipse::config::set(repeatToggle.getID(), Mod::get()->getSavedValue<bool>("video-repeat", true));

    g_eclipseMp3SelectionLabel = tab.addLabel("MP3 sélectionné : aucun");
    g_eclipseMp3PageLabel = tab.addLabel("Fichiers MP3 - page 1/1 - 0 fichiers");
    g_eclipseMp3SlotLabels.clear();
    g_eclipseMp3SlotLabels.reserve(kEclipseFilesPerPage);
    for (std::size_t slot = 0; slot < kEclipseFilesPerPage; ++slot) {
        g_eclipseMp3SlotLabels.push_back(tab.addLabel("MP3 " + std::to_string(slot + 1) + " : (vide)"));
        tab.addButton("Sélectionner le MP3 " + std::to_string(slot + 1), [slot] {
            selectEclipseMp3Slot(slot);
        }).setDescription("Sélectionne le fichier MP3 indiqué sur la ligne au-dessus.");
    }
    tab.addButton("Page précédente (MP3)", [] {
        if (g_eclipseMp3Page > 0) --g_eclipseMp3Page;
        updateEclipseMediaLabels();
    });
    tab.addButton("Page suivante (MP3)", [] {
        if ((g_eclipseMp3Page + 1) * kEclipseFilesPerPage < g_eclipseMp3s.size()) ++g_eclipseMp3Page;
        updateEclipseMediaLabels();
    });
    tab.addButton("Effacer la sélection MP3", [] {
        clearEclipseMp3();
    });

    auto mp3Toggle = tab.addToggle(kEclipseMp3ToggleId, "Utiliser le MP3 sélectionné à la place du son vidéo", [](bool enabled) {
        if (enabled && selectedMp3File(getPaths()).empty()) {
            Mod::get()->setSavedValue("use-mp3-override", false);
            eclipse::config::set(kEclipseMp3ToggleId, false);
            setEclipseVideoStatus("Sélectionne un MP3 avant d’activer le remplacement audio.");
            log::warn("Select an MP3 in the Eclipse tab before enabling the MP3 override.");
            return;
        }
        Mod::get()->setSavedValue("use-mp3-override", enabled);
        if (g_activeMediaLayer) g_activeMediaLayer->reloadAudio();
    });
    mp3Toggle.setDescription("Désactivé : utiliser la piste audio du MP4 si elle existe.");
    bool mp3Enabled = Mod::get()->getSavedValue<bool>("use-mp3-override", false);
    if (mp3Enabled && selectedMp3File(getPaths()).empty()) {
        mp3Enabled = false;
        Mod::get()->setSavedValue("use-mp3-override", false);
    }
    eclipse::config::set(mp3Toggle.getID(), mp3Enabled);

    refreshEclipseMediaLists();
    g_eclipseTabRegistered = true;
}

} // namespace

$on_mod(Loaded) {
    g_geodeBackgroundListener = NodeProvidingEvent("geode-background"_spr).listen(
        [](cocos2d::CCNode*& nodeOut, std::string_view) -> void {
            if (nodeOut || g_requestingGeodeFallback) return;

            // Ask existing providers (including Geode's theme provider) for the original node,
            // then wrap it so the setting can be toggled without reopening the Mods screen.
            cocos2d::CCNode* nativeBackground = nullptr;
            g_requestingGeodeFallback = true;
            std::string themeID;
            ThemeIDProvidingEvent().send(themeID);
            auto backgroundRequest = NodeProvidingEvent("geode-background"_spr);
            // Geode 5.11.2 declares NodeProvidingEvent::send(CCNode*&) without exporting its
            // implementation from the loader DLL. Dispatch through the inline GlobalEvent base,
            // passing the active theme just as the convenience overload does.
            backgroundRequest.GlobalEvent::send(nativeBackground, themeID);
            g_requestingGeodeFallback = false;
            if (!nativeBackground) return;

            auto* mediaLayer = MenuMediaLayer::create(nativeBackground, getPaths(), TintGroup::GeodeMods);
            nodeOut = mediaLayer ? static_cast<cocos2d::CCNode*>(mediaLayer) : nativeBackground;
        },
        geode::Priority::VeryEarly
    );
    g_geodeSettingListener = listenForSettingChanges<bool>(
        "geode-mod-background",
        [](bool enabled) {
            if (g_geodeMediaLayer) g_geodeMediaLayer->setGeodeBackgroundEnabled(enabled);
        },
        Mod::get()
    );

    ensureFolders();
    mountTextureOverrides();

    const auto paths = getPaths();
    std::error_code ec;
    std::filesystem::remove_all(paths.audioCache, ec);
    ec.clear();
    std::filesystem::create_directories(paths.audioCache, ec);
    log::info("Video folder: {}", vwb::compat::pathToUtf8(paths.videos));
    log::info("MP3 folder: {}", vwb::compat::pathToUtf8(paths.mp3s));
}

$on_game(Loaded) {
    registerEclipseWorkbenchTab();
}

$on_game(Exiting) {
    if (g_activeMediaLayer) g_activeMediaLayer->stopPlayback();
    SharedAudioPlayback::get().stopNowIfIdle();
    const auto paths = getPaths();
    std::error_code ec;
    std::filesystem::remove_all(paths.audioCache, ec);
}

class $modify(MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;
        ensureFolders();

        // Geometry Dash / other menu mods use either of these IDs for the menu background.
        auto* fallback = this->getChildByID("background");
        if (!fallback) fallback = this->getChildByID("main-menu-bg");
        const int backgroundZOrder = fallback ? fallback->getZOrder() : -10;
        const int videoZOrder = backgroundZOrder - 1;
        if (!fallback) {
            log::warn("Could not find MenuLayer background node 'background' or 'main-menu-bg'.");
        } else {
            log::info("Found MenuLayer background at z-order {}.", backgroundZOrder);
        }

        auto* mediaLayer = MenuMediaLayer::create(fallback, getPaths(), TintGroup::None);
        if (mediaLayer) {
            // Keep the video behind the original background depth so menu buttons and other UI
            // render above it. The original fallback is hidden once a video frame is ready.
            this->addChild(mediaLayer, videoZOrder);
        }
        return true;
    }
};

class $modify(CreatorLayer) {
    bool init() {
        if (!CreatorLayer::init()) return false;
        addGeometryBackground(this, -2, TintGroup::TileHub);
        return true;
    }
};

class $modify(LevelBrowserLayer) {
    bool init(GJSearchObject* searchObject) {
        if (!LevelBrowserLayer::init(searchObject)) return false;
        const auto searchType = searchObject ? static_cast<int>(searchObject->m_searchType) : -1;
        const auto group = tintGroupForLevelSearch(searchType);
        if (group != TintGroup::None) addGeometryBackground(this, -2, group);
        return true;
    }
};

class $modify(LevelSearchLayer) {
    bool init(int searchType) {
        if (!LevelSearchLayer::init(searchType)) return false;
        addGeometryBackground(this, -3, TintGroup::OnlineDiscovery);
        return true;
    }
};

class $modify(LeaderboardsLayer) {
    bool init(LeaderboardType type, LeaderboardStat stat) {
        if (!LeaderboardsLayer::init(type, stat)) return false;
        addGeometryBackground(this, -2, TintGroup::OnlineDiscovery);
        return true;
    }
};

