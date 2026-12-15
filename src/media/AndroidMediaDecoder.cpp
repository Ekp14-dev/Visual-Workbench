#include "DecoderInterfaces.hpp"

#include <media/NdkImage.h>
#include <media/NdkImageReader.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaExtractor.h>
#include <media/NdkMediaFormat.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <limits>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace {
constexpr std::uint32_t kWavRate = 44100;
constexpr std::uint16_t kWavChannels = 2;
constexpr std::uint16_t kWavBits = 16;
constexpr std::uint16_t kWavBlockAlign = kWavChannels * (kWavBits / 8);
constexpr std::uint32_t kWavBytesPerSecond = kWavRate * kWavBlockAlign;
constexpr std::uint64_t kMaxWavData =
    static_cast<std::uint64_t>(std::numeric_limits<std::uint32_t>::max()) - 36u;
constexpr std::int32_t kColorFormatYuv420Planar = 19;
constexpr std::int32_t kColorFormatYuv420SemiPlanar = 21;
constexpr std::int64_t kCodecTimeoutUs = 10000;

struct ExtractorDeleter {
    void operator()(AMediaExtractor* value) const { if (value) AMediaExtractor_delete(value); }
};
struct FormatDeleter {
    void operator()(AMediaFormat* value) const { if (value) AMediaFormat_delete(value); }
};
struct ImageReaderDeleter {
    void operator()(AImageReader* value) const { if (value) AImageReader_delete(value); }
};
struct ImageDeleter {
    void operator()(AImage* value) const { if (value) AImage_delete(value); }
};
using ExtractorPtr = std::unique_ptr<AMediaExtractor, ExtractorDeleter>;
using FormatPtr = std::unique_ptr<AMediaFormat, FormatDeleter>;
using ImageReaderPtr = std::unique_ptr<AImageReader, ImageReaderDeleter>;
using ImagePtr = std::unique_ptr<AImage, ImageDeleter>;

struct CodecHandle {
    AMediaCodec* value = nullptr;
    bool started = false;
    ~CodecHandle() {
        if (!value) return;
        if (started) AMediaCodec_stop(value);
        AMediaCodec_delete(value);
    }
    CodecHandle() = default;
    CodecHandle(CodecHandle const&) = delete;
    CodecHandle& operator=(CodecHandle const&) = delete;
};

std::string androidError(char const* message, media_status_t status) {
    return std::string(message) + " (Android media status " + std::to_string(static_cast<int>(status)) + ").";
}

bool getInt32(AMediaFormat* format, char const* key, std::int32_t& value) {
    return format && AMediaFormat_getInt32(format, key, &value);
}

ExtractorPtr openExtractor(std::filesystem::path const& path, std::string const& mediaType,
                           std::size_t& selectedTrack, FormatPtr& selectedFormat,
                           std::string& error) {
    auto extractor = ExtractorPtr(AMediaExtractor_new());
    if (!extractor) {
        error = "Could not create the Android media extractor.";
        return {};
    }
    const auto nativePath = path.string();
    const auto setStatus = AMediaExtractor_setDataSource(extractor.get(), nativePath.c_str());
    if (setStatus != AMEDIA_OK) {
        error = androidError("Could not open the selected MP4", setStatus);
        return {};
    }

    const std::size_t count = AMediaExtractor_getTrackCount(extractor.get());
    for (std::size_t index = 0; index < count; ++index) {
        FormatPtr format(AMediaExtractor_getTrackFormat(extractor.get(), index));
        if (!format) continue;
        const char* mime = nullptr;
        if (!AMediaFormat_getString(format.get(), "mime", &mime) || !mime) continue;
        if (std::string_view(mime).rfind(mediaType, 0) != 0) continue;
        const auto selectStatus = AMediaExtractor_selectTrack(extractor.get(), index);
        if (selectStatus != AMEDIA_OK) {
            error = androidError("Could not select the MP4 media track", selectStatus);
            return {};
        }
        selectedTrack = index;
        selectedFormat = std::move(format);
        return extractor;
    }

    error = mediaType == "video/"
        ? "The MP4 does not contain a readable video stream."
        : "The selected MP4 has no readable audio stream.";
    return {};
}

bool createCodec(AMediaFormat* inputFormat, ANativeWindow* surface,
                 CodecHandle& codec, std::string& error) {
    const char* mime = nullptr;
    if (!inputFormat || !AMediaFormat_getString(inputFormat, "mime", &mime) || !mime) {
        error = "The MP4 track has no codec MIME type.";
        return false;
    }
    codec.value = AMediaCodec_createDecoderByType(mime);
    if (!codec.value) {
        error = std::string("Android does not provide a decoder for ") + mime + ".";
        return false;
    }
    const auto configureStatus = AMediaCodec_configure(codec.value, inputFormat, surface, nullptr, 0);
    if (configureStatus != AMEDIA_OK) {
        error = androidError("Could not configure the Android media decoder", configureStatus);
        return false;
    }
    const auto startStatus = AMediaCodec_start(codec.value);
    if (startStatus != AMEDIA_OK) {
        error = androidError("Could not start the Android media decoder", startStatus);
        return false;
    }
    codec.started = true;
    return true;
}

bool queueInput(AMediaExtractor* extractor, AMediaCodec* codec, bool& inputEnded,
                std::string& error) {
    if (inputEnded) return true;
    const ssize_t inputIndex = AMediaCodec_dequeueInputBuffer(codec, kCodecTimeoutUs);
    if (inputIndex == AMEDIACODEC_INFO_TRY_AGAIN_LATER) return true;
    if (inputIndex < 0) {
        error = "Android could not obtain an input buffer for the media decoder.";
        return false;
    }

    size_t capacity = 0;
    std::uint8_t* buffer = AMediaCodec_getInputBuffer(codec, static_cast<std::size_t>(inputIndex), &capacity);
    if (!buffer || capacity == 0) {
        error = "Android returned an invalid media decoder input buffer.";
        return false;
    }

    const ssize_t sampleSize = AMediaExtractor_readSampleData(extractor, buffer, capacity);
    if (sampleSize < 0) {
        const auto status = AMediaCodec_queueInputBuffer(
            codec, static_cast<std::size_t>(inputIndex), 0, 0, 0,
            AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM
        );
        if (status != AMEDIA_OK) {
            error = androidError("Could not signal the end of the media stream", status);
            return false;
        }
        inputEnded = true;
        return true;
    }

    const auto presentationTime = AMediaExtractor_getSampleTime(extractor);
    const auto status = AMediaCodec_queueInputBuffer(
        codec,
        static_cast<std::size_t>(inputIndex),
        0,
        static_cast<std::size_t>(sampleSize),
        static_cast<std::uint64_t>(std::max<std::int64_t>(0, presentationTime)),
        0
    );
    if (status != AMEDIA_OK) {
        error = androidError("Could not submit an MP4 sample to the media decoder", status);
        return false;
    }
    AMediaExtractor_advance(extractor);
    return true;
}

bool waitForTimestamp(std::atomic<bool> const& running, std::int64_t timestampUs,
                      bool& haveClock, std::int64_t& firstTimestamp,
                      std::chrono::steady_clock::time_point& wallStart) {
    using namespace std::chrono_literals;
    if (!haveClock) {
        haveClock = true;
        firstTimestamp = timestampUs;
        wallStart = std::chrono::steady_clock::now();
    }
    const auto elapsedUs = std::max<std::int64_t>(0, timestampUs - firstTimestamp);
    const auto target = wallStart + std::chrono::microseconds(elapsedUs);
    while (running.load()) {
        const auto now = std::chrono::steady_clock::now();
        if (now >= target) return true;
        std::this_thread::sleep_for(std::min(
            target - now,
            std::chrono::duration_cast<std::chrono::steady_clock::duration>(10ms)
        ));
    }
    return false;
}

bool convertYuvImage(AImage* image, VideoFrameRGBA& frame, std::string& error) {
    std::int32_t width = 0;
    std::int32_t height = 0;
    if (AImage_getWidth(image, &width) != AMEDIA_OK || AImage_getHeight(image, &height) != AMEDIA_OK ||
        width <= 0 || height <= 0 || width > 8192 || height > 8192 ||
        static_cast<std::uint64_t>(width) * static_cast<std::uint64_t>(height) > 20000000ull) {
        error = "The Android video dimensions are invalid or too large for a menu background.";
        return false;
    }

    AImageCropRect crop{0, 0, width, height};
    if (AImage_getCropRect(image, &crop) != AMEDIA_OK || crop.left < 0 || crop.top < 0 ||
        crop.right > width || crop.bottom > height || crop.right <= crop.left || crop.bottom <= crop.top) {
        crop = AImageCropRect{0, 0, width, height};
    }
    const std::int32_t outputWidth = crop.right - crop.left;
    const std::int32_t outputHeight = crop.bottom - crop.top;

    std::uint8_t* planes[3] = {nullptr, nullptr, nullptr};
    std::int32_t lengths[3] = {0, 0, 0};
    std::int32_t rowStrides[3] = {0, 0, 0};
    std::int32_t pixelStrides[3] = {0, 0, 0};
    for (int plane = 0; plane < 3; ++plane) {
        if (AImage_getPlaneData(image, plane, &planes[plane], &lengths[plane]) != AMEDIA_OK ||
            AImage_getPlaneRowStride(image, plane, &rowStrides[plane]) != AMEDIA_OK ||
            AImage_getPlanePixelStride(image, plane, &pixelStrides[plane]) != AMEDIA_OK ||
            !planes[plane] || lengths[plane] <= 0 || rowStrides[plane] <= 0 || pixelStrides[plane] <= 0) {
            error = "Android returned an invalid YUV video plane.";
            return false;
        }
    }

    frame.width = static_cast<std::uint32_t>(outputWidth);
    frame.height = static_cast<std::uint32_t>(outputHeight);
    frame.pixels.resize(static_cast<std::size_t>(outputWidth) * outputHeight * 4);
    for (std::int32_t y = 0; y < outputHeight; ++y) {
        const std::int32_t sourceY = crop.top + y;
        for (std::int32_t x = 0; x < outputWidth; ++x) {
            const std::int32_t sourceX = crop.left + x;
            const std::int64_t yOffset = static_cast<std::int64_t>(sourceY) * rowStrides[0] +
                                         static_cast<std::int64_t>(sourceX) * pixelStrides[0];
            const std::int32_t chromaX = sourceX / 2;
            const std::int32_t chromaY = sourceY / 2;
            const std::int64_t uOffset = static_cast<std::int64_t>(chromaY) * rowStrides[1] +
                                         static_cast<std::int64_t>(chromaX) * pixelStrides[1];
            const std::int64_t vOffset = static_cast<std::int64_t>(chromaY) * rowStrides[2] +
                                         static_cast<std::int64_t>(chromaX) * pixelStrides[2];
            if (yOffset >= lengths[0] || uOffset >= lengths[1] || vOffset >= lengths[2]) {
                error = "Android returned a YUV plane smaller than its declared dimensions.";
                return false;
            }

            const int luminance = std::max(0, static_cast<int>(planes[0][yOffset]) - 16);
            const int u = static_cast<int>(planes[1][uOffset]) - 128;
            const int v = static_cast<int>(planes[2][vOffset]) - 128;
            const int c = 298 * luminance;
            const auto clamp8 = [](int value) {
                return static_cast<std::uint8_t>(std::clamp(value, 0, 255));
            };
            const std::size_t output = (static_cast<std::size_t>(y) * outputWidth + x) * 4;
            frame.pixels[output + 0] = clamp8((c + 409 * v + 128) >> 8);
            frame.pixels[output + 1] = clamp8((c - 100 * u - 208 * v + 128) >> 8);
            frame.pixels[output + 2] = clamp8((c + 516 * u + 128) >> 8);
            frame.pixels[output + 3] = 255;
        }
    }
    return true;
}

bool writeWavHeader(std::ofstream& out, std::uint32_t dataBytes,
                    std::uint32_t sampleRate, std::uint16_t channels) {
    const std::uint16_t bits = 16;
    const std::uint16_t align = channels * (bits / 8);
    const std::uint32_t bytesPerSecond = sampleRate * align;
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
    out.write(reinterpret_cast<char const*>(&channels), sizeof(channels));
    out.write(reinterpret_cast<char const*>(&sampleRate), sizeof(sampleRate));
    out.write(reinterpret_cast<char const*>(&bytesPerSecond), sizeof(bytesPerSecond));
    out.write(reinterpret_cast<char const*>(&align), sizeof(align));
    out.write(reinterpret_cast<char const*>(&bits), sizeof(bits));
    out.write("data", 4);
    out.write(reinterpret_cast<char const*>(&dataBytes), sizeof(dataBytes));
    return static_cast<bool>(out);
}

std::int16_t readPcmSample(std::uint8_t const* data, std::int32_t encoding) {
    switch (encoding) {
        case 3: { // unsigned 8-bit PCM
            return static_cast<std::int16_t>((static_cast<int>(*data) - 128) << 8);
        }
        case 4: { // IEEE float PCM
            float value = 0.f;
            std::memcpy(&value, data, sizeof(value));
            value = std::clamp(value, -1.f, 1.f);
            return static_cast<std::int16_t>(std::lrint(value * 32767.f));
        }
        case 21: { // signed packed 24-bit PCM
            std::int32_t value = static_cast<std::int32_t>(data[0]) |
                                 (static_cast<std::int32_t>(data[1]) << 8) |
                                 (static_cast<std::int32_t>(data[2]) << 16);
            if (value & 0x800000) value |= ~0xffffff;
            return static_cast<std::int16_t>(value >> 8);
        }
        case 22: { // signed 32-bit PCM
            std::int32_t value = 0;
            std::memcpy(&value, data, sizeof(value));
            return static_cast<std::int16_t>(value >> 16);
        }
        case 2:
        default: {
            std::int16_t value = 0;
            std::memcpy(&value, data, sizeof(value));
            return value;
        }
    }
}

std::size_t pcmSampleBytes(std::int32_t encoding) {
    switch (encoding) {
        case 3: return 1;
        case 4: return 4;
        case 21: return 3;
        case 22: return 4;
        case 2:
        default: return 2;
    }
}

bool appendPcm16(AMediaCodec* codec, std::size_t index, AMediaCodecBufferInfo const& info,
                 std::int32_t encoding, std::int32_t inputChannels, std::uint16_t outputChannels,
                 std::ofstream& out, std::uint64_t& totalBytes, std::string& error) {
    if (info.size <= 0) return true;
    size_t capacity = 0;
    std::uint8_t* buffer = AMediaCodec_getOutputBuffer(codec, index, &capacity);
    if (!buffer || info.offset < 0 || static_cast<std::uint64_t>(info.offset) + info.size > capacity) {
        error = "Android returned an invalid audio decoder output buffer.";
        return false;
    }

    const std::size_t sampleBytes = pcmSampleBytes(encoding);
    if (inputChannels <= 0 || inputChannels > 32 || sampleBytes == 0) {
        error = "Android returned an unsupported PCM audio layout.";
        return false;
    }
    const std::size_t frameBytes = sampleBytes * static_cast<std::size_t>(inputChannels);
    const std::size_t frames = static_cast<std::size_t>(info.size) / frameBytes;
    const std::size_t bytesPerOutputFrame = outputChannels * sizeof(std::int16_t);
    if (frames > (kMaxWavData - totalBytes) / bytesPerOutputFrame) {
        error = "The extracted MP4 audio is too large for a temporary WAV file.";
        return false;
    }

    auto const* input = buffer + info.offset;
    std::vector<std::int16_t> converted(frames * outputChannels);
    for (std::size_t frame = 0; frame < frames; ++frame) {
        const auto* sampleFrame = input + frame * frameBytes;
        for (std::uint16_t channel = 0; channel < outputChannels; ++channel) {
            const std::int32_t inputChannel = std::min<std::int32_t>(channel, inputChannels - 1);
            converted[frame * outputChannels + channel] =
                readPcmSample(sampleFrame + inputChannel * sampleBytes, encoding);
        }
    }
    if (!converted.empty()) {
        out.write(reinterpret_cast<char const*>(converted.data()),
                  static_cast<std::streamsize>(converted.size() * sizeof(std::int16_t)));
        if (!out) {
            error = "Could not write the temporary MP4 audio file.";
            return false;
        }
        totalBytes += converted.size() * sizeof(std::int16_t);
    }
    return true;
}

class AndroidVideoDecoder final : public VideoDecoder {
public:
    ~AndroidVideoDecoder() override { stop(); }
    bool start(std::filesystem::path const& file, bool loop) override {
        stop();
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_error.clear();
            m_latest = {};
            m_hasLatest = false;
        }
        m_file = file;
        m_loop = loop;
        m_finished.store(false);
        m_running.store(true);
        m_worker = std::thread(&AndroidVideoDecoder::run, this);
        return true;
    }
    void stop() override {
        m_running.store(false);
        if (m_worker.joinable()) m_worker.join();
    }
    bool takeLatest(VideoFrameRGBA& out) override {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!m_hasLatest) return false;
        out = std::move(m_latest);
        m_hasLatest = false;
        return true;
    }
    bool isFinished() const override { return m_finished.load(); }
    std::string getError() const override {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_error;
    }

private:
    void setError(std::string error) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_error = std::move(error);
        m_running.store(false);
    }
    void publish(VideoFrameRGBA&& frame) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_latest = std::move(frame);
        m_hasLatest = true;
    }

    bool decodeOnePass() {
        std::size_t track = 0;
        FormatPtr inputFormat;
        std::string error;
        auto extractor = openExtractor(m_file, "video/", track, inputFormat, error);
        if (!extractor) {
            setError(error);
            return false;
        }

        std::int32_t width = 0;
        std::int32_t height = 0;
        if (!getInt32(inputFormat.get(), "width", width) || !getInt32(inputFormat.get(), "height", height) ||
            width <= 0 || height <= 0 || width > 8192 || height > 8192 ||
            static_cast<std::uint64_t>(width) * height > 20000000ull) {
            setError("The Android video dimensions are invalid or too large for a menu background.");
            return false;
        }

        AImageReader* rawReader = nullptr;
        const auto readerStatus = AImageReader_new(width, height, AIMAGE_FORMAT_YUV_420_888, 3, &rawReader);
        ImageReaderPtr imageReader(rawReader);
        if (readerStatus != AMEDIA_OK || !imageReader) {
            setError(androidError("Could not create an Android video frame reader", readerStatus));
            return false;
        }
        ANativeWindow* window = nullptr;
        const auto windowStatus = AImageReader_getWindow(imageReader.get(), &window);
        if (windowStatus != AMEDIA_OK || !window) {
            setError(androidError("Could not create a native window for video decoding", windowStatus));
            return false;
        }

        CodecHandle codec;
        if (!createCodec(inputFormat.get(), window, codec, error)) {
            setError(error);
            return false;
        }

        bool inputEnded = false;
        bool outputEnded = false;
        bool haveClock = false;
        std::int64_t firstTimestamp = 0;
        std::chrono::steady_clock::time_point wallStart{};
        std::int64_t lastPublishedUs = -1;
        bool sawFrame = false;
        while (m_running.load() && !outputEnded) {
            if (!queueInput(extractor.get(), codec.value, inputEnded, error)) {
                setError(error);
                return false;
            }

            AMediaCodecBufferInfo info{};
            const ssize_t outputIndex = AMediaCodec_dequeueOutputBuffer(codec.value, &info, kCodecTimeoutUs);
            if (outputIndex == AMEDIACODEC_INFO_TRY_AGAIN_LATER ||
                outputIndex == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED ||
                outputIndex == AMEDIACODEC_INFO_OUTPUT_BUFFERS_CHANGED) continue;
            if (outputIndex < 0) {
                setError("Android returned an unexpected video decoder status.");
                return false;
            }

            const bool eos = (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) != 0;
            if (!eos) {
                const std::int64_t timestampUs = std::max<std::int64_t>(0, info.presentationTimeUs);
                const bool tooSoon = lastPublishedUs >= 0 && timestampUs > lastPublishedUs &&
                                     timestampUs - lastPublishedUs < 33333;
                if (tooSoon) {
                    AMediaCodec_releaseOutputBuffer(codec.value, static_cast<std::size_t>(outputIndex), false);
                } else {
                    if (!waitForTimestamp(m_running, timestampUs, haveClock, firstTimestamp, wallStart)) {
                        AMediaCodec_releaseOutputBuffer(codec.value, static_cast<std::size_t>(outputIndex), false);
                        break;
                    }
                    const auto releaseStatus = AMediaCodec_releaseOutputBuffer(
                        codec.value, static_cast<std::size_t>(outputIndex), true
                    );
                    if (releaseStatus != AMEDIA_OK) {
                        setError(androidError("Could not render a decoded Android video frame", releaseStatus));
                        return false;
                    }

                    ImagePtr image;
                    media_status_t imageStatus = AMEDIA_IMGREADER_NO_BUFFER_AVAILABLE;
                    for (int attempt = 0; attempt < 100 && m_running.load(); ++attempt) {
                        AImage* rawImage = nullptr;
                        imageStatus = AImageReader_acquireLatestImage(imageReader.get(), &rawImage);
                        image.reset(rawImage);
                        if (imageStatus == AMEDIA_OK && image) break;
                        if (imageStatus != AMEDIA_IMGREADER_NO_BUFFER_AVAILABLE) break;
                        std::this_thread::sleep_for(std::chrono::milliseconds(2));
                    }
                    if (!m_running.load()) break;
                    if (imageStatus != AMEDIA_OK || !image) {
                        setError(androidError("Could not retrieve a decoded Android video frame", imageStatus));
                        return false;
                    }
                    VideoFrameRGBA frame;
                    if (!convertYuvImage(image.get(), frame, error)) {
                        setError(error);
                        return false;
                    }
                    publish(std::move(frame));
                    sawFrame = true;
                    lastPublishedUs = timestampUs;
                }
            } else {
                AMediaCodec_releaseOutputBuffer(codec.value, static_cast<std::size_t>(outputIndex), false);
            }
            if (eos) outputEnded = true;
        }

        if (outputEnded && !sawFrame && m_running.load()) {
            setError("No video frames were found in the selected MP4.");
            return false;
        }
        return outputEnded;
    }

    void run() {
        while (m_running.load()) {
            const bool finished = decodeOnePass();
            if (!finished) break;
            if (!m_loop) {
                m_running.store(false);
                break;
            }
        }
        m_finished.store(true);
    }

    std::filesystem::path m_file;
    bool m_loop = true;
    std::atomic<bool> m_running{false};
    std::atomic<bool> m_finished{false};
    std::thread m_worker;
    mutable std::mutex m_mutex;
    VideoFrameRGBA m_latest;
    bool m_hasLatest = false;
    std::string m_error;
};

class AndroidAudioDecoder final : public AudioDecoder {
public:
    ~AndroidAudioDecoder() override { stop(); }
    bool start(std::filesystem::path const& input, std::filesystem::path const& output) override {
        stop();
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_error.clear();
        }
        m_input = input;
        m_output = output;
        m_finished.store(false);
        m_running.store(true);
        m_worker = std::thread(&AndroidAudioDecoder::run, this);
        return true;
    }
    void stop() override {
        m_running.store(false);
        if (m_worker.joinable()) m_worker.join();
    }
    bool isFinished() const override { return m_finished.load(); }
    std::string getError() const override {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_error;
    }

private:
    void setError(std::string error) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_error = std::move(error);
        m_running.store(false);
    }

    void run() {
        std::string error;
        std::size_t track = 0;
        FormatPtr inputFormat;
        auto extractor = openExtractor(m_input, "audio/", track, inputFormat, error);
        if (!extractor) {
            setError(error);
            m_finished.store(true);
            return;
        }

        std::int32_t sampleRate = 0;
        std::int32_t inputChannels = 0;
        getInt32(inputFormat.get(), "sample-rate", sampleRate);
        getInt32(inputFormat.get(), "channel-count", inputChannels);
        if (sampleRate <= 0) sampleRate = static_cast<std::int32_t>(kWavRate);
        if (inputChannels <= 0) inputChannels = 2;
        const std::uint16_t outputChannels = static_cast<std::uint16_t>(std::clamp(inputChannels, 1, 2));

        CodecHandle codec;
        if (!createCodec(inputFormat.get(), nullptr, codec, error)) {
            setError(error);
            m_finished.store(true);
            return;
        }

        std::ofstream out(m_output, std::ios::binary | std::ios::trunc);
        if (!out || !writeWavHeader(out, 0, static_cast<std::uint32_t>(sampleRate), outputChannels)) {
            setError("Could not create the temporary MP4 audio file.");
            out.close();
            m_finished.store(true);
            return;
        }

        std::uint64_t dataBytes = 0;
        bool inputEnded = false;
        bool outputEnded = false;
        std::int32_t pcmEncoding = 2;
        while (m_running.load() && !outputEnded) {
            if (!queueInput(extractor.get(), codec.value, inputEnded, error)) {
                setError(error);
                break;
            }

            AMediaCodecBufferInfo info{};
            const ssize_t outputIndex = AMediaCodec_dequeueOutputBuffer(codec.value, &info, kCodecTimeoutUs);
            if (outputIndex == AMEDIACODEC_INFO_TRY_AGAIN_LATER ||
                outputIndex == AMEDIACODEC_INFO_OUTPUT_BUFFERS_CHANGED) continue;
            if (outputIndex == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) {
                FormatPtr format(AMediaCodec_getOutputFormat(codec.value));
                std::int32_t newRate = sampleRate;
                std::int32_t newChannels = inputChannels;
                std::int32_t newEncoding = 2;
                getInt32(format.get(), "sample-rate", newRate);
                getInt32(format.get(), "channel-count", newChannels);
                getInt32(format.get(), "pcm-encoding", newEncoding);
                if (newRate <= 0 || newChannels <= 0 || newChannels > 32) {
                    setError("Android returned an unsupported decoded audio format.");
                    break;
                }
                if (dataBytes > 0 && (newRate != sampleRate || std::clamp(newChannels, 1, 2) != outputChannels)) {
                    setError("The Android MP4 audio format changed while it was being decoded.");
                    break;
                }
                sampleRate = newRate;
                inputChannels = newChannels;
                pcmEncoding = newEncoding;
                if (dataBytes == 0 && !writeWavHeader(out, 0, static_cast<std::uint32_t>(sampleRate), outputChannels)) {
                    setError("Could not update the temporary MP4 audio format.");
                    break;
                }
                continue;
            }
            if (outputIndex < 0) {
                setError("Android returned an unexpected audio decoder status.");
                break;
            }

            if (info.size > 0 && !appendPcm16(
                    codec.value, static_cast<std::size_t>(outputIndex), info, pcmEncoding,
                    inputChannels, outputChannels, out, dataBytes, error)) {
                setError(error);
                AMediaCodec_releaseOutputBuffer(codec.value, static_cast<std::size_t>(outputIndex), false);
                break;
            }
            const bool eos = (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) != 0;
            AMediaCodec_releaseOutputBuffer(codec.value, static_cast<std::size_t>(outputIndex), false);
            if (eos) outputEnded = true;
        }

        const bool cancelled = !m_running.load() && !outputEnded && getError().empty();
        if (getError().empty() && !cancelled && dataBytes == 0) {
            setError("No audio samples were found in the selected MP4.");
        }
        if (getError().empty() && !cancelled && dataBytes > 0 &&
            !writeWavHeader(out, static_cast<std::uint32_t>(dataBytes),
                            static_cast<std::uint32_t>(sampleRate), outputChannels)) {
            setError("Could not finalize the temporary MP4 audio file.");
        }
        out.flush();
        if (!out && getError().empty() && !cancelled) {
            setError("Could not finish writing the temporary MP4 audio file.");
        }
        out.close();
        if (cancelled || !getError().empty()) {
            std::error_code ec;
            std::filesystem::remove(m_output, ec);
        }
        m_running.store(false);
        m_finished.store(true);
    }

    std::filesystem::path m_input;
    std::filesystem::path m_output;
    std::atomic<bool> m_running{false};
    std::atomic<bool> m_finished{false};
    std::thread m_worker;
    mutable std::mutex m_mutex;
    std::string m_error;
};
} // namespace

std::unique_ptr<VideoDecoder> createAndroidVideoDecoder() {
    return std::make_unique<AndroidVideoDecoder>();
}

std::unique_ptr<AudioDecoder> createAndroidAudioDecoder() {
    return std::make_unique<AndroidAudioDecoder>();
}
