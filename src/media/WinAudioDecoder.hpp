#pragma once

#include "DecoderInterfaces.hpp"

#include <atomic>
#include <mutex>
#include <thread>

// Windows Media Foundation backend. Extracts the first audio stream from an MP4
// to a temporary PCM WAV file away from the game thread.
class WinAudioDecoder final : public AudioDecoder {
public:
    WinAudioDecoder() = default;
    ~WinAudioDecoder() override;

    WinAudioDecoder(WinAudioDecoder const&) = delete;
    WinAudioDecoder& operator=(WinAudioDecoder const&) = delete;

    bool start(std::filesystem::path const& input, std::filesystem::path const& output) override;
    void stop() override;
    bool isFinished() const override;
    std::string getError() const override;

private:
    void run();
    void setError(std::string message);

    std::filesystem::path m_input;
    std::filesystem::path m_output;
    std::atomic<bool> m_running{ false };
    std::atomic<bool> m_finished{ false };
    std::thread m_worker;
    mutable std::mutex m_mutex;
    std::string m_error;
};
