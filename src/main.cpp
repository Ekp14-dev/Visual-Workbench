#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <Geode/Geode.hpp>
#include <Geode/binding/FMODAudioEngine.hpp>
#include <Geode/cocos/platform/CCFileUtils.h>
#include <Geode/cocos/layers_scenes_transitions_nodes/CCLayer.h>
#include <Geode/cocos/label_nodes/CCLabelBMFont.h>
#include <Geode/cocos/menu_nodes/CCMenu.h>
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
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

using namespace geode::prelude;

namespace {
constexpr char kTexturePackId[] = "oshi.visual-workbench.local-overrides";
constexpr char kOverlayId[] = "oshi-visual-workbench-overlay";
constexpr char kTextureFolderNote[] =
    "Drop replacement PNG/PLIST files here using their original resource names.\n"
    "For mod assets, create a subfolder named with the exact Geode mod ID.\n"
    "Restart Geometry Dash after editing files.\n";
constexpr std::size_t kFilesPerPage = 6;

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

cocos2d::CCLabelBMFont* makeLabel(
    std::string const& text,
    cocos2d::CCPoint position,
    float scale,
    cocos2d::ccColor3B color,
    cocos2d::CCPoint anchor = {0.5f, 0.5f}
) {
    auto* label = cocos2d::CCLabelBMFont::create(text.c_str(), "bigFont.fnt");
    if (!label) return nullptr;
    label->setScale(scale);
    label->setColor(color);
    label->setAnchorPoint(anchor);
    label->setPosition(position);
    return label;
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

    void update(float) override {
        if (m_videoDecoder) {
            VideoFrameRGBA frame;
            if (m_videoDecoder->takeLatest(frame)) {
                showFrame(frame);
                startPendingAudio();
            }

            const auto error = m_videoDecoder->getError();
            if (!error.empty() && !m_videoErrorReported) {
                log::warn("Menu video: {}", error);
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
        m_pendingAudioFile.clear();
        m_pendingAudioVideo.clear();
        if (m_sprite) m_sprite->setVisible(false);
        if (m_fallbackBackground) m_fallbackBackground->setVisible(true);
        if (m_videoFile.empty()) {
            log::info("Menu video cleared; using the normal Geometry Dash background.");
            return;
        }

        log::info("Selected menu video: {}", utils::string::pathToString(m_videoFile));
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
        if (g_menuMediaLayer == this) g_menuMediaLayer = nullptr;
    }

private:
    bool initWithPaths(cocos2d::CCNode* fallbackBackground, WorkbenchPaths paths) {
        if (!cocos2d::CCLayer::init()) return false;
        m_fallbackBackground = fallbackBackground;
        m_paths = std::move(paths);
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
        m_videoDecoder = std::make_unique<WinVideoDecoder>();
        if (!m_videoDecoder->start(m_videoFile, m_videoRepeat)) {
            log::warn("Could not start the selected menu video.");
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
        reloadAll();
    }

    void showFrame(VideoFrameRGBA const& frame) {
        if (frame.width == 0 || frame.height == 0 || frame.pixels.empty()) return;

        auto* texture = new cocos2d::CCTexture2D();
        const auto contentSize = cocos2d::CCSize(
            static_cast<float>(frame.width),
            static_cast<float>(frame.height)
        );
        if (!texture->initWithData(
                frame.pixels.data(),
                kCCTexture2DPixelFormat_RGBA8888,
                frame.width,
                frame.height,
                contentSize)) {
            texture->release();
            return;
        }
        texture->autorelease();

        if (!m_sprite) {
            m_sprite = cocos2d::CCSprite::createWithTexture(texture);
            if (!m_sprite) return;
            m_sprite->setAnchorPoint({0.5f, 0.5f});
            addChild(m_sprite, -1);
        } else {
            m_sprite->setTexture(texture);
            m_sprite->setTextureRect(CCRectMake(
                0.f,
                0.f,
                static_cast<float>(frame.width),
                static_cast<float>(frame.height)
            ));
        }
        m_sprite->setVisible(true);
        if (!m_videoFrameReported) {
            log::info("Displayed first frame of menu video: {}.", utils::string::pathToString(m_videoFile));
            m_videoFrameReported = true;
        }

        const auto winSize = cocos2d::CCDirector::sharedDirector()->getWinSize();
        const float sx = winSize.width / static_cast<float>(frame.width);
        const float sy = winSize.height / static_cast<float>(frame.height);
        m_sprite->setScale(std::max(sx, sy));
        m_sprite->setPosition({winSize.width / 2.f, winSize.height / 2.f});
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
    bool m_videoFrameReported = false;
    bool m_audioStarted = false;
};

class WorkbenchOverlay final : public cocos2d::CCLayer {
public:
    static WorkbenchOverlay* create() {
        auto* layer = new WorkbenchOverlay();
        if (layer && layer->init()) {
            layer->autorelease();
            return layer;
        }
        CC_SAFE_DELETE(layer);
        return nullptr;
    }

    bool init() override {
        if (!cocos2d::CCLayer::init()) return false;
        setID(kOverlayId);
        if (!ensureFolders()) return false;
        refreshLists();
        buildUI();
        return true;
    }

    void onExit() override {
        cocos2d::CCLayer::onExit();
    }

    void onClose(cocos2d::CCObject*) {
        removeFromParentAndCleanup(true);
    }

    void onVideoFolder(cocos2d::CCObject*) {
        const auto paths = getPaths();
        ensureFolders();
        if (!utils::file::openFolder(paths.videos)) {
            log::warn("Could not open the MP4 folder: {}", utils::string::pathToString(paths.videos));
        }
    }

    void onVideoRefresh(cocos2d::CCObject*) {
        refreshLists();
        buildUI();
    }

    void onVideoMode(cocos2d::CCObject*) {
        const bool current = Mod::get()->getSavedValue<bool>("video-repeat", true);
        Mod::get()->setSavedValue("video-repeat", !current);
        if (g_menuMediaLayer) g_menuMediaLayer->reloadAll();
        buildUI();
    }

    void onVideoPrev(cocos2d::CCObject*) {
        if (m_videoPage > 0) --m_videoPage;
        buildUI();
    }

    void onVideoNext(cocos2d::CCObject*) {
        if ((m_videoPage + 1) * kFilesPerPage < m_videos.size()) ++m_videoPage;
        buildUI();
    }

    void onVideoSelect(cocos2d::CCObject* sender) {
        const int tag = static_cast<cocos2d::CCNode*>(sender)->getTag();
        std::string name;
        if (tag > 0 && static_cast<std::size_t>(tag - 1) < m_videos.size()) {
            name = utils::string::pathToString(m_videos[static_cast<std::size_t>(tag - 1)].filename());
        }
        Mod::get()->setSavedValue("selected-video", name);
        if (g_menuMediaLayer) g_menuMediaLayer->reloadAll();
        buildUI();
    }

    void onMp3Folder(cocos2d::CCObject*) {
        const auto paths = getPaths();
        ensureFolders();
        if (!utils::file::openFolder(paths.mp3s)) {
            log::warn("Could not open the MP3 folder: {}", utils::string::pathToString(paths.mp3s));
        }
    }

    void onMp3Refresh(cocos2d::CCObject*) {
        refreshLists();
        buildUI();
    }

    void onMp3Prev(cocos2d::CCObject*) {
        if (m_mp3Page > 0) --m_mp3Page;
        buildUI();
    }

    void onMp3Next(cocos2d::CCObject*) {
        if ((m_mp3Page + 1) * kFilesPerPage < m_mp3s.size()) ++m_mp3Page;
        buildUI();
    }

    void onMp3Select(cocos2d::CCObject* sender) {
        const int tag = static_cast<cocos2d::CCNode*>(sender)->getTag();
        std::string name;
        if (tag > 0 && static_cast<std::size_t>(tag - 1) < m_mp3s.size()) {
            name = utils::string::pathToString(m_mp3s[static_cast<std::size_t>(tag - 1)].filename());
        }
        Mod::get()->setSavedValue("selected-mp3", name);
        const bool useMp3 = Mod::get()->getSavedValue<bool>("use-mp3-override", false);
        if (useMp3 && g_menuMediaLayer) {
            g_menuMediaLayer->reloadAudio();
            m_notice = "Selected MP3 is active.";
        } else if (!name.empty()) {
            m_notice = "MP3 selected: switch replacement ON to hear it.";
        }
        buildUI();
    }

    void onMp3Override(cocos2d::CCObject*) {
        const bool current = Mod::get()->getSavedValue<bool>("use-mp3-override", false);
        if (!current && selectedMp3File(getPaths()).empty()) {
            m_notice = "Choose an MP3 first, then enable replacement.";
            buildUI();
            return;
        }
        Mod::get()->setSavedValue("use-mp3-override", !current);
        m_notice.clear();
        if (g_menuMediaLayer) g_menuMediaLayer->reloadAll();
        buildUI();
    }

private:
    void refreshLists() {
        const auto paths = getPaths();
        m_videos = listFiles(paths.videos, ".mp4");
        m_mp3s = listFiles(paths.mp3s, ".mp3");
        const auto maxVideoPage = m_videos.empty() ? 0u : static_cast<unsigned>((m_videos.size() - 1) / kFilesPerPage);
        const auto maxMp3Page = m_mp3s.empty() ? 0u : static_cast<unsigned>((m_mp3s.size() - 1) / kFilesPerPage);
        m_videoPage = std::min(m_videoPage, static_cast<std::size_t>(maxVideoPage));
        m_mp3Page = std::min(m_mp3Page, static_cast<std::size_t>(maxMp3Page));
    }

    std::string displayName(std::filesystem::path const& path) const {
        auto name = utils::string::pathToString(path.filename());
        constexpr std::size_t kMaxBytes = 30;
        if (name.size() > kMaxBytes) name = name.substr(0, kMaxBytes - 3) + "...";
        return name;
    }

    void addPanel(float x, float y, float width, float height, std::string const& title) {
        auto* panel = cocos2d::CCLayerColor::create(cocos2d::ccc4(17, 17, 21, 242), width, height);
        if (!panel) return;
        panel->setPosition({x, y});
        addChild(panel, 1);

        auto* bar = cocos2d::CCLayerColor::create(cocos2d::ccc4(174, 38, 181, 255), width, 28.f);
        if (bar) {
            bar->setPosition({x, y + height - 28.f});
            addChild(bar, 2);
        }
        if (auto* label = makeLabel(title, {x + width / 2.f, y + height - 14.f}, 0.58f, cocos2d::ccc3(255, 255, 255))) {
            addChild(label, 3);
        }
    }

    void addHint(
        std::string const& text,
        cocos2d::CCPoint position,
        float scale = 0.38f,
        float maxWidth = 0.f
    ) {
        auto* label = makeLabel(text, position, 1.f, cocos2d::ccc3(180, 180, 188));
        if (!label) return;
        if (maxWidth <= 0.f) maxWidth = m_defaultPanelTextWidth;
        const float textWidth = label->getContentSize().width;
        if (maxWidth > 0.f && textWidth > 0.f) scale = std::min(scale, maxWidth / textWidth);
        label->setScale(scale);
        addChild(label, 4);
    }

    cocos2d::CCMenuItemLabel* addButton(
        cocos2d::CCMenu* menu,
        std::string const& text,
        cocos2d::CCPoint position,
        cocos2d::SEL_MenuHandler callback,
        cocos2d::ccColor3B color = cocos2d::ccc3(225, 225, 230),
        int tag = 0,
        float scale = 0.48f,
        float maxWidth = 0.f
    ) {
        auto* label = cocos2d::CCLabelBMFont::create(text.c_str(), "bigFont.fnt");
        if (!label) return nullptr;
        if (maxWidth <= 0.f) maxWidth = m_defaultPanelTextWidth;
        const float textWidth = label->getContentSize().width;
        if (maxWidth > 0.f && textWidth > 0.f) scale = std::min(scale, maxWidth / textWidth);
        label->setScale(scale);
        label->setColor(color);
        auto* item = cocos2d::CCMenuItemLabel::create(label, this, callback);
        if (!item) return nullptr;
        item->setTag(tag);
        item->setPosition(position);
        menu->addChild(item);
        return item;
    }

    void buildUI() {
        removeAllChildrenWithCleanup(true);
        const auto winSize = cocos2d::CCDirector::sharedDirector()->getWinSize();
        auto* dim = cocos2d::CCLayerColor::create(cocos2d::ccc4(0, 0, 0, 86), winSize.width, winSize.height);
        if (dim) addChild(dim, 0);

        const float fullWidth = std::min(900.f, winSize.width - 36.f);
        const float panelHeight = std::min(560.f, winSize.height - 36.f);
        const float gap = 12.f;
        const float panelWidth = (fullWidth - gap) / 2.f;
        m_defaultPanelTextWidth = std::max(120.f, panelWidth - 36.f);
        const float x1 = (winSize.width - fullWidth) / 2.f;
        const float y = (winSize.height - panelHeight) / 2.f;
        const float x2 = x1 + panelWidth + gap;

        addPanel(x1, y, panelWidth, panelHeight, "VIDEO");
        addPanel(x2, y, panelWidth, panelHeight, "MP3");

        auto* menu = cocos2d::CCMenu::create();
        if (!menu) return;
        menu->setPosition({0.f, 0.f});
        addChild(menu, 20);

        const float controlScale = panelWidth < 330.f ? 0.28f : 0.32f;
        const float top = y + panelHeight;
        const float leftInset = x1 + 18.f;
        const float rightInset = x2 + 18.f;
        const float rowRight1 = x1 + panelWidth - 18.f;
        const float rowRight2 = x2 + panelWidth - 18.f;
        const float center1 = x1 + panelWidth / 2.f;
        const float center2 = x2 + panelWidth / 2.f;

        // A small close control at the far-right end of the MP3 title bar.
        addButton(menu, "X", {rowRight2 - 2.f, top - 14.f}, menu_selector(WorkbenchOverlay::onClose),
                  cocos2d::ccc3(255, 255, 255), 0, 0.52f);

        addButton(menu, "Open MP4 folder", {center1 - panelWidth * 0.22f, top - 52.f},
                  menu_selector(WorkbenchOverlay::onVideoFolder), cocos2d::ccc3(240, 235, 245), 0, controlScale,
                  panelWidth * 0.38f);
        addButton(menu, "Refresh", {center1 + panelWidth * 0.22f, top - 52.f},
                  menu_selector(WorkbenchOverlay::onVideoRefresh), cocos2d::ccc3(150, 235, 160), 0, controlScale,
                  panelWidth * 0.24f);
        addHint("Add .mp4 files, then refresh the list", {center1, top - 73.f}, 0.34f);

        const bool repeatVideo = Mod::get()->getSavedValue<bool>("video-repeat", true);
        const auto modeText = repeatVideo ? "End: repeat this video" : "End: play next (playlist)";
        addButton(menu, modeText, {center1, top - 99.f}, menu_selector(WorkbenchOverlay::onVideoMode),
                  cocos2d::ccc3(190, 225, 255), 0, controlScale);
        addHint("Select a row to use it as the menu background", {center1, top - 123.f}, 0.33f);

        const auto selectedVideo = Mod::get()->getSavedValue<std::string>("selected-video", "");
        const float videoListTop = top - 151.f;
        const float fileScale = panelWidth < 330.f ? 0.24f : 0.28f;
        addButton(menu, "[ ] No video (normal background)", {center1, videoListTop},
                  menu_selector(WorkbenchOverlay::onVideoSelect),
                  selectedVideo.empty() ? cocos2d::ccc3(92, 245, 116) : cocos2d::ccc3(205, 205, 210),
                  0, fileScale);
        if (m_videos.empty()) {
            addHint("No .mp4 files found", {center1, videoListTop - 34.f}, 0.39f);
        } else {
            const std::size_t videoStart = m_videoPage * kFilesPerPage;
            const std::size_t videoEnd = std::min(videoStart + kFilesPerPage, m_videos.size());
            for (std::size_t i = videoStart; i < videoEnd; ++i) {
                const auto name = utils::string::pathToString(m_videos[i].filename());
                const bool selected = (name == selectedVideo);
                const auto text = std::string(selected ? "> " : "  ") + displayName(m_videos[i]);
                addButton(menu, text, {center1, videoListTop - 31.f * static_cast<float>(i - videoStart + 1)},
                          menu_selector(WorkbenchOverlay::onVideoSelect),
                          selected ? cocos2d::ccc3(92, 245, 116) : cocos2d::ccc3(205, 205, 210),
                          static_cast<int>(i + 1), fileScale);
            }
        }
        const auto videoPages = std::max<std::size_t>(1, (m_videos.size() + kFilesPerPage - 1) / kFilesPerPage);
        if (m_videoPage > 0) {
            addButton(menu, "< Prev", {leftInset + 34.f, y + 25.f}, menu_selector(WorkbenchOverlay::onVideoPrev),
                      cocos2d::ccc3(210, 210, 215), 0, controlScale);
        }
        addHint("Page " + std::to_string(m_videoPage + 1) + "/" + std::to_string(videoPages), {center1, y + 25.f}, 0.36f);
        if ((m_videoPage + 1) * kFilesPerPage < m_videos.size()) {
            addButton(menu, "Next >", {rowRight1 - 34.f, y + 25.f}, menu_selector(WorkbenchOverlay::onVideoNext),
                      cocos2d::ccc3(210, 210, 215), 0, controlScale);
        }

        addButton(menu, "Open MP3 folder", {center2 - panelWidth * 0.22f, top - 52.f},
                  menu_selector(WorkbenchOverlay::onMp3Folder), cocos2d::ccc3(240, 235, 245), 0, controlScale,
                  panelWidth * 0.38f);
        addButton(menu, "Refresh", {center2 + panelWidth * 0.22f, top - 52.f},
                  menu_selector(WorkbenchOverlay::onMp3Refresh), cocos2d::ccc3(150, 235, 160), 0, controlScale,
                  panelWidth * 0.24f);
        addHint("Add .mp3 files, then refresh the list", {center2, top - 73.f}, 0.34f);

        const bool useMp3 = Mod::get()->getSavedValue<bool>("use-mp3-override", false);
        addButton(menu, useMp3 ? "Use MP3 instead (MP4 muted): ON" : "Use MP3 instead (MP4 muted): OFF",
                  {center2, top - 101.f}, menu_selector(WorkbenchOverlay::onMp3Override),
                  useMp3 ? cocos2d::ccc3(92, 245, 116) : cocos2d::ccc3(205, 205, 210), 0, controlScale);
        addHint(useMp3 ? "Selected MP3 replaces menuLoop.mp3" : "Default: use MP4 audio, if present",
                {center2, top - 124.f}, 0.34f);
        if (!m_notice.empty()) addHint(m_notice, {center2, top - 145.f}, 0.31f);

        const auto selectedMp3 = Mod::get()->getSavedValue<std::string>("selected-mp3", "");
        const float mp3ListTop = top - 166.f;
        if (m_mp3s.empty()) {
            addHint("No .mp3 files found", {center2, mp3ListTop}, 0.39f);
        } else {
            const std::size_t mp3Start = m_mp3Page * kFilesPerPage;
            const std::size_t mp3End = std::min(mp3Start + kFilesPerPage, m_mp3s.size());
            for (std::size_t i = mp3Start; i < mp3End; ++i) {
                const auto name = utils::string::pathToString(m_mp3s[i].filename());
                const bool selected = (name == selectedMp3);
                const auto text = std::string(selected ? "> " : "  ") + displayName(m_mp3s[i]);
                addButton(menu, text, {center2, mp3ListTop - 31.f * static_cast<float>(i - mp3Start)},
                          menu_selector(WorkbenchOverlay::onMp3Select),
                          selected ? cocos2d::ccc3(92, 245, 116) : cocos2d::ccc3(205, 205, 210),
                          static_cast<int>(i + 1), fileScale);
            }
        }
        const auto mp3Pages = std::max<std::size_t>(1, (m_mp3s.size() + kFilesPerPage - 1) / kFilesPerPage);
        if (m_mp3Page > 0) {
            addButton(menu, "< Prev", {rightInset + 34.f, y + 25.f}, menu_selector(WorkbenchOverlay::onMp3Prev),
                      cocos2d::ccc3(210, 210, 215), 0, controlScale);
        }
        addHint("Page " + std::to_string(m_mp3Page + 1) + "/" + std::to_string(mp3Pages), {center2, y + 25.f}, 0.36f);
        if ((m_mp3Page + 1) * kFilesPerPage < m_mp3s.size()) {
            addButton(menu, "Next >", {rowRight2 - 34.f, y + 25.f}, menu_selector(WorkbenchOverlay::onMp3Next),
                      cocos2d::ccc3(210, 210, 215), 0, controlScale);
        }
    }

    std::vector<std::filesystem::path> m_videos;
    std::vector<std::filesystem::path> m_mp3s;
    std::size_t m_videoPage = 0;
    std::size_t m_mp3Page = 0;
    std::string m_notice;
    float m_defaultPanelTextWidth = 0.f;
};

void toggleWorkbenchOverlay() {
    auto* director = cocos2d::CCDirector::sharedDirector();
    auto* scene = director ? director->getRunningScene() : nullptr;
    if (!scene) return;

    if (auto* existing = scene->getChildByID(kOverlayId)) {
        existing->removeFromParentAndCleanup(true);
        return;
    }

    if (auto* overlay = WorkbenchOverlay::create()) {
        scene->addChild(overlay, 10000);
    }
}

void registerEclipseWorkbenchTab() {
    auto tab = eclipse::MenuTab::find("Video / MP3");
    tab.addLabel("Oshi Visual Workbench");
    tab.addButton("Open Video / MP3 selector", [] {
        toggleWorkbenchOverlay();
    }).setDescription("Select a menu background video and soundtrack.");
    tab.addButton("Open MP4 folder", [] {
        const auto paths = getPaths();
        ensureFolders();
        if (!utils::file::openFolder(paths.videos)) {
            log::warn("Could not open the MP4 folder: {}", utils::string::pathToString(paths.videos));
        }
    });
    tab.addButton("Open MP3 folder", [] {
        const auto paths = getPaths();
        ensureFolders();
        if (!utils::file::openFolder(paths.mp3s)) {
            log::warn("Could not open the MP3 folder: {}", utils::string::pathToString(paths.mp3s));
        }
    });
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
    // Eclipse exposes an optional API; the existing O-key overlay still works without Eclipse.
    registerEclipseWorkbenchTab();

    listenForKeybindSettingPresses(
        "open-menu",
        [](Keybind const&, bool down, bool repeat, double) {
            if (down && !repeat) toggleWorkbenchOverlay();
        }
    );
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
        if (!fallback) {
            log::warn("Could not find MenuLayer background node 'background' or 'main-menu-bg'.");
        } else {
            log::info("Found MenuLayer background at z-order {}.", backgroundZOrder);
        }

        auto* mediaLayer = MenuMediaLayer::create(fallback, getPaths());
        if (mediaLayer) {
            // Match the original background's depth so no sibling background can cover the video.
            this->addChild(mediaLayer, backgroundZOrder);
        }
        return true;
    }
};
