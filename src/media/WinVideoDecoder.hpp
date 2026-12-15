#pragma once

#include "DecoderInterfaces.hpp"

#include <atomic>
#include <mutex>
#include <thread>

// Windows Media Foundation backend. It keeps only the newest decoded frame,
// so a slow render thread cannot build an unbounded frame queue.
class WinVideoDecoder final : public VideoDecoder {
public:
    WinVideoDecoder() = default;
    ~WinVideoDecoder() override;

    WinVideoDecoder(WinVideoDecoder const&) = delete;
    WinVideoDecoder& operator=(WinVideoDecoder const&) = delete;

    bool start(std::filesystem::path const& file, bool loop) override;
    void stop() override;
    bool takeLatest(VideoFrameRGBA& out) override;
    bool isFinished() const override;
    std::string getError() const override;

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
