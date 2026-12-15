#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <Geode/Geode.hpp>
#include <Geode/binding/FMODAudioEngine.hpp>
#include <Geode/cocos/platform/CCFileUtils.h>
#include <Geode/cocos/layers_scenes_transitions_nodes/CCLayer.h>
#include <Geode/cocos/sprite_nodes/CCSprite.h>
#include <Geode/cocos/textures/CCTexture2D.h>
#include <Geode/loader/GameEvent.hpp>
#include <Geode/loader/SettingV3.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/utils/file.hpp>
#include <Geode/utils/string.hpp>
#include <eclipse.eclipse-menu/include/eclipse.hpp>

#include "media/WinAudioDecoder.hpp"
#include "media/WinVideoDecoder.hpp"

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

struct WorkbenchPaths {
    std::filesystem::path root;
    std::filesystem::path texturePack;
    std::filesystem::path media;
    std::filesystem::path videos;
    std::filesystem::path mp3s;
    std::filesystem::path audioCache;
};

class MenuMediaLayer;
MenuMediaLayer* g_menuMediaLayer = nullptr;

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

WorkbenchPaths getPaths() {
    const auto root = Mod::get()->getConfigDir();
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
            log::error("Could not create folder {}: {}", utils::string::pathToString(folder), ec.message());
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
    pack.m_paths.push_back(utils::string::pathToString(paths.texturePack));
    fileUtils->addTexturePack(pack);
    fileUtils->purgeCachedEntries();
    log::info("Mounted local texture folder: {}", utils::string::pathToString(paths.texturePack));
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
        const auto ext = utils::string::toLower(utils::string::pathToString(it->path().extension()));
        if (ext == extension) files.push_back(it->path());
    }

    std::sort(files.begin(), files.end(), [](auto const& a, auto const& b) {
        return utils::string::pathToString(a.filename()) < utils::string::pathToString(b.filename());
    });
    return files;
}

std::filesystem::path selectedFile(std::string_view savedKey, std::filesystem::path const& folder) {
    const auto savedName = Mod::get()->getSavedValue<std::string>(savedKey, "");
    if (savedName.empty()) return {};

    // Only filenames are persisted. This prevents a corrupted setting from escaping the mod folder.
    auto filename = std::filesystem::path(utils::string::utf8ToWide(savedName));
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
    auto name = utils::string::pathToString(path.filename());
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
            const auto filename = utils::string::pathToString(g_eclipseVideos[index].filename());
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
            const auto filename = utils::string::pathToString(g_eclipseMp3s[index].filename());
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
    const auto source = utils::string::pathToString(videoFile);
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

class MenuMediaLayer final : public cocos2d::CCLayer {
public:
    static MenuMediaLayer* create(cocos2d::CCNode* fallbackBackground, WorkbenchPaths paths) {
        auto* layer = new MenuMediaLayer();
        if (layer && layer->initWithPaths(fallbackBackground, std::move(paths))) {
            layer->autorelease();
            return layer;
        }
        CC_SAFE_DELETE(layer);
        return nullptr;
    }

    ~MenuMediaLayer() override {
        stopPlayback();
    }

    void update(float dt) override {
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
                startPendingAudio();
            }

            const auto error = m_videoDecoder->getError();
            if (!error.empty() && !m_videoErrorReported) {
                log::warn("Menu video: {}", error);
                setEclipseVideoStatus("Échec du décodage : " + error);
                m_videoErrorReported = true;
                if (m_fallbackBackground) m_fallbackBackground->setVisible(true);
                if (m_sprite) m_sprite->setVisible(false);
                m_pendingAudioFile.clear();
                m_pendingAudioVideo.clear();
                if (!hasActiveMp3Override()) {
                    if (m_audioStarted) stopOwnedAudio();
                    playMenuLoop();
                }
                m_videoDecoder->stop();
                m_videoDecoder.reset();
            } else if (m_videoDecoder && m_videoDecoder->isFinished() && !m_videoRepeat) {
                advanceToNextVideo();
            }
        }

        if (m_audioDecoder && m_audioDecoder->isFinished()) {
            const auto error = m_audioDecoder->getError();
            const auto decodedVideo = m_audioDecodeVideo;
            m_audioDecoder->stop();
            m_audioDecoder.reset();

            if (decodedVideo == m_videoFile && !hasActiveMp3Override()) {
                bool extractedAudioReady = false;
                if (error.empty()) {
                    const auto cache = audioCachePath(decodedVideo, m_paths);
                    if (isFreshAudioCache(cache, decodedVideo)) {
                        m_pendingAudioFile = cache;
                        m_pendingAudioVideo = decodedVideo;
                        extractedAudioReady = true;
                    }
                } else if (error != "The selected MP4 has no readable audio stream." &&
                           error != "No audio samples were found in the selected MP4.") {
                    log::warn("MP4 audio: {}", error);
                }

                // Show the video immediately while audio is extracted in the background.
                // Once ready, restart at frame one so the picture and soundtrack stay aligned.
                if (extractedAudioReady && !m_videoErrorReported) {
                    stopVideoDecoder();
                    startVideoDecoder();
                }
            }
        }
    }

    void onExit() override {
        stopPlayback();
        m_fallbackBackground = nullptr;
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
        m_pendingAudioFile.clear();
        m_pendingAudioVideo.clear();
        if (m_sprite) m_sprite->setVisible(false);
        if (m_fallbackBackground) m_fallbackBackground->setVisible(true);
        if (m_videoFile.empty()) {
            log::info("Menu video cleared; using the normal Geometry Dash background.");
            setEclipseVideoStatus("Aucune vidéo sélectionnée; fond Geometry Dash normal.");
            return;
        }

        log::info("Selected menu video: {}", utils::string::pathToString(m_videoFile));
        setEclipseVideoStatus("Ouverture de " + compactMediaName(m_videoFile) + "; attente de la première image.");
        // Never delay the visual background while an MP4 soundtrack is being extracted.
        startVideoDecoder();
    }

    void reloadAudio() {
        stopAudioDecoder();
        m_pendingAudioFile.clear();
        m_pendingAudioVideo.clear();
        const bool previouslyOwnedAudio = m_audioStarted;
        if (previouslyOwnedAudio) {
            stopOwnedAudio();
        }

        const auto mp3 = selectedMp3File(m_paths);
        if (hasActiveMp3Override() && !mp3.empty()) {
            playOwnedAudio(mp3);
            return;
        }

        if (m_videoFile.empty()) {
            if (previouslyOwnedAudio) playMenuLoop();
            return;
        }

        const auto cache = audioCachePath(m_videoFile, m_paths);
        if (isFreshAudioCache(cache, m_videoFile)) {
            m_pendingAudioFile = cache;
            m_pendingAudioVideo = m_videoFile;
            return;
        }

        if (previouslyOwnedAudio) playMenuLoop();

        m_audioDecodeVideo = m_videoFile;
        m_audioDecoder = std::make_unique<WinAudioDecoder>();
        if (!m_audioDecoder->start(m_videoFile, cache)) {
            log::warn("Could not start the MP4 audio decoder.");
            m_audioDecoder.reset();
        }
    }

    void stopPlayback() {
        stopVideoDecoder();
        stopAudioDecoder();
        m_pendingAudioFile.clear();
        m_pendingAudioVideo.clear();
        if (m_audioStarted) stopOwnedAudio();
        if (m_fallbackBackground) m_fallbackBackground->setVisible(true);
        if (m_sprite) m_sprite->setVisible(false);
        if (g_menuMediaLayer == this) {
            g_menuMediaLayer = nullptr;
            setEclipseVideoStatus("Arrêté; le menu principal n’est pas actif.");
        }
    }

private:
    bool initWithPaths(cocos2d::CCNode* fallbackBackground, WorkbenchPaths paths) {
        if (!cocos2d::CCLayer::init()) return false;
        m_fallbackBackground = fallbackBackground;
        m_paths = std::move(paths);

        // Give this background layer an explicit bottom-left origin and viewport-sized space.
        // That keeps the centered sprite from inheriting an unexpected layer anchor/offset.
        const auto winSize = cocos2d::CCDirector::sharedDirector()->getWinSize();
        setContentSize(winSize);
        setAnchorPoint({0.f, 0.f});
        setPosition({0.f, 0.f});

        ensureFolders();
        g_menuMediaLayer = this;
        scheduleUpdate();
        reloadAll();
        return true;
    }

    void stopVideoDecoder() {
        if (m_videoDecoder) {
            m_videoDecoder->stop();
            m_videoDecoder.reset();
        }
    }

    void stopAudioDecoder() {
        if (m_audioDecoder) {
            m_audioDecoder->stop();
            m_audioDecoder.reset();
        }
    }

    bool hasActiveMp3Override() const {
        return Mod::get()->getSavedValue<bool>("use-mp3-override", false) &&
               !selectedMp3File(m_paths).empty();
    }

    void startVideoDecoder() {
        if (m_videoFile.empty()) return;
        if (m_videoDecoder) {
            m_videoDecoder->stop();
            m_videoDecoder.reset();
        }
        m_videoWaitSeconds = 0.f;
        m_videoWaitWarningReported = false;
        m_videoFrameReceived = false;
        m_videoFrameReported = false;
        m_videoRenderErrorReported = false;
        setEclipseVideoStatus("Décodage de " + compactMediaName(m_videoFile) + " avec Media Foundation.");
        m_videoDecoder = std::make_unique<WinVideoDecoder>();
        if (!m_videoDecoder->start(m_videoFile, m_videoRepeat)) {
            log::warn("Could not start the selected menu video.");
            setEclipseVideoStatus("Impossible de démarrer le décodeur vidéo.");
            m_videoDecoder.reset();
        }
    }

    void startPendingAudio() {
        if (m_pendingAudioFile.empty() || m_pendingAudioVideo != m_videoFile) return;
        const auto file = m_pendingAudioFile;
        m_pendingAudioFile.clear();
        m_pendingAudioVideo.clear();
        playOwnedAudio(file);
    }

    void playOwnedAudio(std::filesystem::path const& file) {
        auto* audioEngine = FMODAudioEngine::sharedEngine();
        if (!audioEngine) return;
        const auto path = utils::string::pathToString(file);
        audioEngine->playMusic(gd::string(path.c_str()), true, 0.25f, 0);
        m_audioStarted = true;
        log::info("Playing menu audio: {}", path);
    }

    void playMenuLoop() {
        auto* audioEngine = FMODAudioEngine::sharedEngine();
        if (audioEngine) {
            audioEngine->playMusic(gd::string("menuLoop.mp3"), true, 0.25f, 0);
        }
    }

    void stopOwnedAudio() {
        if (auto* audioEngine = FMODAudioEngine::sharedEngine()) {
            audioEngine->stopMusic(0);
        }
        m_audioStarted = false;
    }

    void advanceToNextVideo() {
        const auto videos = listFiles(m_paths.videos, ".mp4");
        if (videos.empty()) {
            Mod::get()->setSavedValue("selected-video", std::string{});
            refreshEclipseMediaLists();
            reloadAll();
            return;
        }

        const auto currentName = utils::string::pathToString(m_videoFile.filename());
        auto current = std::find_if(videos.begin(), videos.end(), [&](auto const& file) {
            return utils::string::pathToString(file.filename()) == currentName;
        });
        std::size_t index = 0;
        if (current != videos.end()) {
            index = (static_cast<std::size_t>(std::distance(videos.begin(), current)) + 1) % videos.size();
        }
        Mod::get()->setSavedValue("selected-video", utils::string::pathToString(videos[index].filename()));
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
            return;
        }

        if (!m_videoDumpReported) {
            const auto dumpPath = m_paths.media / "menu-video-decoded-first-frame.bmp";
            if (writeFrameDiagnosticBmp(dumpPath, frame)) {
                log::info("Saved upright decoded-video diagnostic frame: {}.", utils::string::pathToString(dumpPath));
            } else {
                log::warn("Could not save decoded-video diagnostic frame: {}.", utils::string::pathToString(dumpPath));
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
            log::info("Displayed first frame of menu video: {}.", utils::string::pathToString(m_videoFile));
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
    WorkbenchPaths m_paths;
    std::filesystem::path m_videoFile;
    std::filesystem::path m_audioDecodeVideo;
    std::filesystem::path m_pendingAudioFile;
    std::filesystem::path m_pendingAudioVideo;
    std::unique_ptr<WinVideoDecoder> m_videoDecoder;
    std::unique_ptr<WinAudioDecoder> m_audioDecoder;
    bool m_videoRepeat = true;
    bool m_videoErrorReported = false;
    bool m_videoFrameReceived = false;
    bool m_videoFrameReported = false;
    bool m_videoRenderErrorReported = false;
    bool m_videoWaitWarningReported = false;
    bool m_videoTransformReported = false;
    bool m_videoDumpReported = false;
    float m_videoWaitSeconds = 0.f;
    bool m_audioStarted = false;
};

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

    const auto name = utils::string::pathToString(file.filename());
    Mod::get()->setSavedValue("selected-video", name);
    updateEclipseMediaLabels();
    if (g_menuMediaLayer) {
        g_menuMediaLayer->reloadAll();
    } else {
        setEclipseVideoStatus("Sélection enregistrée. Retourne au menu principal pour lancer la vidéo.");
    }
    log::info("Eclipse selected menu video: {}", utils::string::pathToString(file));
}

void clearEclipseVideo() {
    Mod::get()->setSavedValue("selected-video", std::string{});
    updateEclipseMediaLabels();
    if (g_menuMediaLayer) g_menuMediaLayer->reloadAll();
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

    Mod::get()->setSavedValue("selected-mp3", utils::string::pathToString(file.filename()));
    updateEclipseMediaLabels();
    if (Mod::get()->getSavedValue<bool>("use-mp3-override", false) && g_menuMediaLayer) {
        g_menuMediaLayer->reloadAudio();
    }
}

void clearEclipseMp3() {
    Mod::get()->setSavedValue("selected-mp3", std::string{});
    Mod::get()->setSavedValue("use-mp3-override", false);
    eclipse::config::set(kEclipseMp3ToggleId, false);
    updateEclipseMediaLabels();
    if (g_menuMediaLayer) g_menuMediaLayer->reloadAudio();
}

void openMediaFolder(std::filesystem::path const& folder, char const* description) {
    ensureFolders();
    if (!utils::file::openFolder(folder)) {
        log::warn("Could not open {} folder: {}", description, utils::string::pathToString(folder));
    }
}

void registerEclipseWorkbenchTab() {
    if (g_eclipseTabRegistered) return;

    auto tab = eclipse::MenuTab::find("Video / MP3");
    tab.addLabel("Oshi Visual Workbench");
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
        if (g_menuMediaLayer) g_menuMediaLayer->reloadVideo();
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
        if (g_menuMediaLayer) g_menuMediaLayer->reloadAudio();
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
    ensureFolders();
    mountTextureOverrides();

    const auto paths = getPaths();
    std::error_code ec;
    std::filesystem::remove_all(paths.audioCache, ec);
    ec.clear();
    std::filesystem::create_directories(paths.audioCache, ec);
    log::info("Video folder: {}", utils::string::pathToString(paths.videos));
    log::info("MP3 folder: {}", utils::string::pathToString(paths.mp3s));
}

$on_game(Loaded) {
    registerEclipseWorkbenchTab();
}

$on_game(Exiting) {
    if (g_menuMediaLayer) g_menuMediaLayer->stopPlayback();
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

        auto* mediaLayer = MenuMediaLayer::create(fallback, getPaths());
        if (mediaLayer) {
            // Keep the video behind the original background depth so menu buttons and other UI
            // render above it. The original fallback is hidden once a video frame is ready.
            this->addChild(mediaLayer, videoZOrder);
        }
        return true;
    }
};
