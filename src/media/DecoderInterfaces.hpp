#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

struct VideoFrameRGBA {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint8_t> pixels;
};

// Platform-neutral contract used by the menu renderer. Each supported platform
// supplies an implementation backed by its native media APIs.
class VideoDecoder {
public:
    virtual ~VideoDecoder() = default;
    virtual bool start(std::filesystem::path const& file, bool loop) = 0;
    virtual void stop() = 0;
    virtual bool takeLatest(VideoFrameRGBA& out) = 0;
    virtual bool isFinished() const = 0;
    virtual std::string getError() const = 0;
};

// Decodes an MP4 soundtrack into the cache format consumed by FMODAudioEngine.
class AudioDecoder {
public:
    virtual ~AudioDecoder() = default;
    virtual bool start(std::filesystem::path const& input, std::filesystem::path const& output) = 0;
    virtual void stop() = 0;
    virtual bool isFinished() const = 0;
    virtual std::string getError() const = 0;
};

// Returns nullptr on platforms whose native decoder backend has not been ported yet.
std::unique_ptr<VideoDecoder> createVideoDecoder();
std::unique_ptr<AudioDecoder> createAudioDecoder();
