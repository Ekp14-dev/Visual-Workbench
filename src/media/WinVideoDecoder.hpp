#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct VideoFrameRGBA {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint8_t> pixels;
};

// Windows Media Foundation decoder. It keeps only the newest decoded frame,
// so a slow render thread cannot build an unbounded frame queue.
class WinVideoDecoder final {
public:
    WinVideoDecoder() = default;
    ~WinVideoDecoder();

    WinVideoDecoder(WinVideoDecoder const&) = delete;
    WinVideoDecoder& operator=(WinVideoDecoder const&) = delete;

    bool start(std::filesystem::path const& file, bool loop);
    void stop();
    bool takeLatest(VideoFrameRGBA& out);
    bool isFinished() const;
    std::string getError() const;

private:
    void run();
    void setError(std::string message);

    std::filesystem::path m_file;
    std::atomic<bool> m_running{ false };
    std::atomic<bool> m_finished{ false };
    bool m_loop = true;
    std::thread m_worker;
    mutable std::mutex m_mutex;
    VideoFrameRGBA m_latest;
    bool m_hasLatest = false;
    std::string m_error;
};
