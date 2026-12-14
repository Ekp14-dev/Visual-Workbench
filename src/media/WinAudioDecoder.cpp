#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "WinAudioDecoder.hpp"

#include <Windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mferror.h>
#include <mfreadwrite.h>
#include <wrl/client.h>

#include <cstdint>
#include <fstream>
#include <limits>
#include <utility>

using Microsoft::WRL::ComPtr;

namespace {
constexpr std::uint32_t kSampleRate = 44100;
constexpr std::uint16_t kChannels = 2;
constexpr std::uint16_t kBitsPerSample = 16;
constexpr std::uint16_t kBlockAlign = kChannels * (kBitsPerSample / 8);
constexpr std::uint32_t kBytesPerSecond = kSampleRate * kBlockAlign;

bool writeWavHeader(std::ofstream& out, std::uint32_t dataBytes) {
    const std::uint32_t riffSize = 36u + dataBytes;
    const std::uint32_t fmtSize = 16u;
    const std::uint16_t pcmFormat = 1u;

    out.seekp(0, std::ios::beg);
    out.write("RIFF", 4);
    out.write(reinterpret_cast<char const*>(&riffSize), sizeof(riffSize));
    out.write("WAVE", 4);
    out.write("fmt ", 4);
    out.write(reinterpret_cast<char const*>(&fmtSize), sizeof(fmtSize));
    out.write(reinterpret_cast<char const*>(&pcmFormat), sizeof(pcmFormat));
    out.write(reinterpret_cast<char const*>(&kChannels), sizeof(kChannels));
    out.write(reinterpret_cast<char const*>(&kSampleRate), sizeof(kSampleRate));
    out.write(reinterpret_cast<char const*>(&kBytesPerSecond), sizeof(kBytesPerSecond));
    out.write(reinterpret_cast<char const*>(&kBlockAlign), sizeof(kBlockAlign));
    out.write(reinterpret_cast<char const*>(&kBitsPerSample), sizeof(kBitsPerSample));
    out.write("data", 4);
    out.write(reinterpret_cast<char const*>(&dataBytes), sizeof(dataBytes));
    return static_cast<bool>(out);
}
} // namespace

WinAudioDecoder::~WinAudioDecoder() {
    stop();
}

bool WinAudioDecoder::start(std::filesystem::path const& input, std::filesystem::path const& output) {
    stop();
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_error.clear();
    }
    m_input = input;
    m_output = output;
    m_finished.store(false);
    m_running.store(true);
    m_worker = std::thread(&WinAudioDecoder::run, this);
    return true;
}

void WinAudioDecoder::stop() {
    m_running.store(false);
    if (m_worker.joinable()) {
        m_worker.join();
    }
}

bool WinAudioDecoder::isFinished() const {
    return m_finished.load();
}

std::string WinAudioDecoder::getError() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_error;
}

void WinAudioDecoder::setError(std::string message) {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_error = std::move(message);
    }
    m_running.store(false);
}

void WinAudioDecoder::run() {
    const HRESULT coResult = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    bool shouldUninitializeCOM = SUCCEEDED(coResult);
    if (FAILED(coResult) && coResult != RPC_E_CHANGED_MODE) {
        setError("Could not initialize COM for MP4 audio decoding.");
        m_finished.store(true);
        return;
    }

    HRESULT hr = MFStartup(MF_VERSION, MFSTARTUP_FULL);
    if (FAILED(hr)) {
        setError("Media Foundation could not start for MP4 audio decoding.");
        if (shouldUninitializeCOM) CoUninitialize();
        m_finished.store(true);
        return;
    }
    bool mediaFoundationStarted = true;

    ComPtr<IMFSourceReader> reader;
    hr = MFCreateSourceReaderFromURL(m_input.c_str(), nullptr, reader.GetAddressOf());
    if (FAILED(hr) || !reader) {
        setError("Could not open the selected MP4 audio stream.");
        MFShutdown();
        if (shouldUninitializeCOM) CoUninitialize();
        m_finished.store(true);
        return;
    }

    auto cleanupMediaFoundation = [&] {
        reader.Reset();
        if (mediaFoundationStarted) {
            MFShutdown();
            mediaFoundationStarted = false;
        }
        if (shouldUninitializeCOM) {
            CoUninitialize();
            shouldUninitializeCOM = false;
        }
    };

    reader->SetStreamSelection(MF_SOURCE_READER_ALL_STREAMS, FALSE);
    hr = reader->SetStreamSelection(MF_SOURCE_READER_FIRST_AUDIO_STREAM, TRUE);
    if (FAILED(hr)) {
        setError("The selected MP4 has no readable audio stream.");
        cleanupMediaFoundation();
        m_finished.store(true);
        return;
    }

    ComPtr<IMFMediaType> outputType;
    hr = MFCreateMediaType(outputType.GetAddressOf());
    if (SUCCEEDED(hr)) hr = outputType->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
    if (SUCCEEDED(hr)) hr = outputType->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
    if (SUCCEEDED(hr)) hr = outputType->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, kChannels);
    if (SUCCEEDED(hr)) hr = outputType->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, kSampleRate);
    if (SUCCEEDED(hr)) hr = outputType->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, kBitsPerSample);
    if (SUCCEEDED(hr)) hr = outputType->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, kBlockAlign);
    if (SUCCEEDED(hr)) hr = outputType->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, kBytesPerSecond);
    if (SUCCEEDED(hr)) hr = outputType->SetUINT32(MF_MT_ALL_SAMPLES_INDEPENDENT, TRUE);
    if (SUCCEEDED(hr)) {
        hr = reader->SetCurrentMediaType(MF_SOURCE_READER_FIRST_AUDIO_STREAM, nullptr, outputType.Get());
    }
    if (FAILED(hr)) {
        setError("Windows Media Foundation could not convert the MP4 audio to PCM.");
        cleanupMediaFoundation();
        m_finished.store(true);
        return;
    }

    std::ofstream out(m_output, std::ios::binary | std::ios::trunc);
    if (!out || !writeWavHeader(out, 0)) {
        setError("Could not create the temporary MP4 audio file.");
        out.close();
        cleanupMediaFoundation();
        m_finished.store(true);
        return;
    }

    std::uint64_t dataBytes = 0;
    bool reachedEnd = false;
    while (m_running.load()) {
        DWORD actualStream = 0;
        DWORD flags = 0;
        LONGLONG timestamp = 0;
        ComPtr<IMFSample> sample;
        hr = reader->ReadSample(
            MF_SOURCE_READER_FIRST_AUDIO_STREAM,
            0,
            &actualStream,
            &flags,
            &timestamp,
            sample.GetAddressOf()
        );
        if (FAILED(hr)) {
            setError("Media Foundation stopped decoding the MP4 audio.");
            break;
        }

        if (sample) {
            ComPtr<IMFMediaBuffer> buffer;
            hr = sample->ConvertToContiguousBuffer(buffer.GetAddressOf());
            if (SUCCEEDED(hr) && buffer) {
                BYTE* source = nullptr;
                DWORD maxLength = 0;
                DWORD currentLength = 0;
                hr = buffer->Lock(&source, &maxLength, &currentLength);
                if (SUCCEEDED(hr) && source) {
                    constexpr std::uint64_t kMaxWavData =
                        static_cast<std::uint64_t>(std::numeric_limits<std::uint32_t>::max()) - 36u;
                    if (dataBytes + currentLength > kMaxWavData) {
                        buffer->Unlock();
                        setError("The extracted MP4 audio is too large for a temporary WAV file.");
                        break;
                    }
                    if (currentLength > 0) {
                        out.write(reinterpret_cast<char const*>(source), currentLength);
                        dataBytes += currentLength;
                    }
                    buffer->Unlock();
                    if (!out) {
                        setError("Could not write the temporary MP4 audio file.");
                        break;
                    }
                }
            }
        }

        if ((flags & MF_SOURCE_READERF_ENDOFSTREAM) != 0) {
            reachedEnd = true;
            break;
        }
    }

    const bool wasCancelled = !m_running.load() && getError().empty() && !reachedEnd;
    if (getError().empty() && !wasCancelled && dataBytes == 0) {
        setError("No audio samples were found in the selected MP4.");
    }

    if (getError().empty() && !wasCancelled && dataBytes > 0) {
        if (!writeWavHeader(out, static_cast<std::uint32_t>(dataBytes))) {
            setError("Could not finalize the temporary MP4 audio file.");
        }
    }

    out.flush();
    if (!out && getError().empty() && !wasCancelled) {
        setError("Could not finish writing the temporary MP4 audio file.");
    }
    out.close();
    cleanupMediaFoundation();

    if (wasCancelled || !getError().empty()) {
        std::error_code ec;
        std::filesystem::remove(m_output, ec);
    }
    m_finished.store(true);
}
