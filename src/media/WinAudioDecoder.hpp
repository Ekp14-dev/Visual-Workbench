#pragma once

#include <atomic>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>

// Extracts the first audio stream from an MP4 to a temporary PCM WAV file.
// The work runs off the game thread; the main thread polls isFinished().
class WinAudioDecoder final {
public:
    WinAudioDecoder() = default;
    ~WinAudioDecoder();

    WinAudioDecoder(WinAudioDecoder const&) = delete;
    WinAudioDecoder& operator=(WinAudioDecoder const&) = delete;

    bool start(std::filesystem::path const& input, std::filesystem::path const& output);
    void stop();
    bool isFinished() const;
    std::string getError() const;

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
