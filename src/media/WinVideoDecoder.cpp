#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "WinVideoDecoder.hpp"

#include <Geode/Geode.hpp>
#include <Windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mferror.h>
#include <mfreadwrite.h>
#include <propvarutil.h>
#include <wrl/client.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <limits>
#include <utility>

using Microsoft::WRL::ComPtr;
using namespace geode::prelude;

WinVideoDecoder::~WinVideoDecoder() {
    stop();
}

bool WinVideoDecoder::start(std::filesystem::path const& file, bool loop) {
    stop();
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_error.clear();
        m_hasLatest = false;
        m_latest = {};
    }

    m_file = file;
    m_loop = loop;
    m_finished.store(false);
    m_running.store(true);
    m_worker = std::thread(&WinVideoDecoder::run, this);
    return true;
}

void WinVideoDecoder::stop() {
    m_running.store(false);
    if (m_worker.joinable()) {
        m_worker.join();
    }
}

bool WinVideoDecoder::takeLatest(VideoFrameRGBA& out) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_hasLatest) {
        return false;
    }
    out = std::move(m_latest);
    m_hasLatest = false;
    return true;
}

bool WinVideoDecoder::isFinished() const {
    return m_finished.load();
}

std::string WinVideoDecoder::getError() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_error;
}

void WinVideoDecoder::setError(std::string message) {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_error = std::move(message);
    }
    m_running.store(false);
}

void WinVideoDecoder::run() {
    const HRESULT coResult = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool shouldUninitializeCOM = SUCCEEDED(coResult);
    if (FAILED(coResult) && coResult != RPC_E_CHANGED_MODE) {
        setError("Could not initialize COM for Media Foundation.");
        m_finished.store(true);
        return;
    }

    HRESULT hr = MFStartup(MF_VERSION, MFSTARTUP_FULL);
    if (FAILED(hr)) {
        setError("Media Foundation could not start. Windows Media Foundation is required.");
        if (shouldUninitializeCOM) CoUninitialize();
        m_finished.store(true);
        return;
    }

    ComPtr<IMFAttributes> readerAttributes;
    hr = MFCreateAttributes(readerAttributes.GetAddressOf(), 1);
    if (SUCCEEDED(hr)) {
        // Required by Media Foundation's Source Reader to insert YUV-to-RGB32 conversion.
        // Without it, H.264 MP4s can open but fail at SetCurrentMediaType(RGB32).
        hr = readerAttributes->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);
    }
    if (FAILED(hr)) {
        setError("Could not enable Media Foundation video pixel-format conversion.");
        MFShutdown();
        if (shouldUninitializeCOM) CoUninitialize();
        m_finished.store(true);
        return;
    }

    ComPtr<IMFSourceReader> reader;
    hr = MFCreateSourceReaderFromURL(m_file.c_str(), readerAttributes.Get(), reader.GetAddressOf());
    if (FAILED(hr) || !reader) {
        setError("Could not open the selected MP4. Use a Windows-supported MP4 codec such as H.264.");
        MFShutdown();
        if (shouldUninitializeCOM) CoUninitialize();
        m_finished.store(true);
        return;
    }

    reader->SetStreamSelection(MF_SOURCE_READER_ALL_STREAMS, FALSE);
    hr = reader->SetStreamSelection(MF_SOURCE_READER_FIRST_VIDEO_STREAM, TRUE);
    if (FAILED(hr)) {
        setError("The MP4 does not contain a readable video stream.");
        MFShutdown();
        if (shouldUninitializeCOM) CoUninitialize();
        m_finished.store(true);
        return;
    }

    ComPtr<IMFMediaType> outputType;
    hr = MFCreateMediaType(outputType.GetAddressOf());
    if (SUCCEEDED(hr)) hr = outputType->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    if (SUCCEEDED(hr)) hr = outputType->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
    if (SUCCEEDED(hr)) hr = outputType->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
    if (SUCCEEDED(hr)) {
        hr = reader->SetCurrentMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM, nullptr, outputType.Get());
    }
    if (FAILED(hr)) {
        setError("Windows Media Foundation could not convert this video's pixel format.");
        MFShutdown();
        if (shouldUninitializeCOM) CoUninitialize();
        m_finished.store(true);
        return;
    }

    ComPtr<IMFMediaType> currentType;
    hr = reader->GetCurrentMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM, currentType.GetAddressOf());
    UINT32 width = 0;
    UINT32 height = 0;
    if (FAILED(hr) || !currentType ||
        FAILED(MFGetAttributeSize(currentType.Get(), MF_MT_FRAME_SIZE, &width, &height)) ||
        width == 0 || height == 0) {
        setError("Could not read the video's frame dimensions.");
        MFShutdown();
        if (shouldUninitializeCOM) CoUninitialize();
        m_finished.store(true);
        return;
    }

    // Bound memory use if a malformed file reports unreasonable dimensions.
    if (width > 8192 || height > 8192 || static_cast<std::uint64_t>(width) * height > 50000000ull) {
        setError("The video dimensions are too large for a menu background.");
        MFShutdown();
        if (shouldUninitializeCOM) CoUninitialize();
        m_finished.store(true);
        return;
    }

    UINT32 strideBits = 0;
    LONG stride = static_cast<LONG>(width * 4);
    if (SUCCEEDED(currentType->GetUINT32(MF_MT_DEFAULT_STRIDE, &strideBits))) {
        stride = static_cast<LONG>(static_cast<INT32>(strideBits));
    }
    const std::uint32_t sourceStride = static_cast<std::uint32_t>(std::abs(stride));
    if (sourceStride < width * 4) {
        setError("The video decoder returned an invalid frame stride.");
        MFShutdown();
        if (shouldUninitializeCOM) CoUninitialize();
        m_finished.store(true);
        return;
    }
    log::info(
        "Media Foundation video output: RGB32 {}x{}, signed stride={} bytes, absolute stride={} bytes, tight RGBA rows={} bytes.",
        width,
        height,
        stride,
        sourceStride,
        static_cast<std::uint64_t>(width) * 4
    );

    bool firstBufferReported = false;
    bool haveClock = false;
    LONGLONG firstTimestamp = 0;
    LONGLONG lastPublishedTimestamp = std::numeric_limits<LONGLONG>::min();
    std::chrono::steady_clock::time_point wallStart{};
    constexpr LONGLONG kMinFrameInterval100ns = 333333; // Cap GPU uploads at about 30 fps.

    while (m_running.load()) {
        DWORD actualStream = 0;
        DWORD flags = 0;
        LONGLONG timestamp = 0;
        ComPtr<IMFSample> sample;
        hr = reader->ReadSample(
            MF_SOURCE_READER_FIRST_VIDEO_STREAM,
            0,
            &actualStream,
            &flags,
            &timestamp,
            sample.GetAddressOf()
        );
        if (FAILED(hr)) {
            setError("Media Foundation stopped decoding the background video.");
            break;
        }

        if ((flags & MF_SOURCE_READERF_ENDOFSTREAM) != 0) {
            if (!m_loop) {
                m_finished.store(true);
                m_running.store(false);
                break;
            }

            PROPVARIANT position;
            PropVariantInit(&position);
            position.vt = VT_I8;
            position.hVal.QuadPart = 0;
            hr = reader->SetCurrentPosition(GUID_NULL, position);
            PropVariantClear(&position);
            if (FAILED(hr)) {
                setError("Could not seek to the beginning of the video for looping.");
                break;
            }
            haveClock = false;
            lastPublishedTimestamp = std::numeric_limits<LONGLONG>::min();
            continue;
        }
        if (!sample) continue;

        if (lastPublishedTimestamp != std::numeric_limits<LONGLONG>::min() &&
            timestamp > lastPublishedTimestamp &&
            timestamp - lastPublishedTimestamp < kMinFrameInterval100ns) {
            continue;
        }

        if (!haveClock) {
            firstTimestamp = timestamp;
            wallStart = std::chrono::steady_clock::now();
            haveClock = true;
        }
        const LONGLONG elapsed100ns = std::max<LONGLONG>(0, timestamp - firstTimestamp);
        const auto target = wallStart + std::chrono::microseconds(elapsed100ns / 10);
        if (target > std::chrono::steady_clock::now()) {
            std::this_thread::sleep_until(target);
        }
        if (!m_running.load()) break;

        ComPtr<IMFMediaBuffer> buffer;
        hr = sample->ConvertToContiguousBuffer(buffer.GetAddressOf());
        if (FAILED(hr) || !buffer) {
            setError("Media Foundation returned a video sample without an accessible pixel buffer.");
            break;
        }

        BYTE* source = nullptr;
        DWORD maxLength = 0;
        DWORD currentLength = 0;
        hr = buffer->Lock(&source, &maxLength, &currentLength);
        if (FAILED(hr) || !source) {
            setError("Could not lock the decoded video frame's pixel buffer.");
            break;
        }

        const std::uint64_t required = static_cast<std::uint64_t>(sourceStride) * height;
        if (!firstBufferReported) {
            log::info(
                "Media Foundation first sample buffer: current={} bytes, capacity={} bytes, required={} bytes, rows={}x{} at {} bytes/row.",
                currentLength,
                maxLength,
                required,
                height,
                width,
                sourceStride
            );
            firstBufferReported = true;
        }
        if (currentLength < required) {
            buffer->Unlock();
            setError("A decoded video frame was shorter than expected.");
            break;
        }

        VideoFrameRGBA frame;
        frame.width = width;
        frame.height = height;
        frame.pixels.resize(static_cast<std::size_t>(width) * height * 4);

        for (UINT32 y = 0; y < height; ++y) {
            const UINT32 sourceY = stride >= 0 ? y : (height - 1 - y);
            const BYTE* srcRow = source + static_cast<std::size_t>(sourceY) * sourceStride;
            // Cocos' raw texture data is upside-down relative to a video frame, so write rows in reverse order.
            BYTE* dstRow = frame.pixels.data() + static_cast<std::size_t>(height - 1 - y) * width * 4;
            for (UINT32 x = 0; x < width; ++x) {
                const std::size_t si = static_cast<std::size_t>(x) * 4;
                const std::size_t di = static_cast<std::size_t>(x) * 4;
                // MF RGB32 is stored as B, G, R, X on little-endian Windows.
                dstRow[di + 0] = srcRow[si + 2];
                dstRow[di + 1] = srcRow[si + 1];
                dstRow[di + 2] = srcRow[si + 0];
                dstRow[di + 3] = 255;
            }
        }
        buffer->Unlock();

        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_latest = std::move(frame);
            m_hasLatest = true;
        }
        lastPublishedTimestamp = timestamp;
    }

    reader.Reset();
    MFShutdown();
    if (shouldUninitializeCOM) CoUninitialize();
    m_finished.store(true);
}
