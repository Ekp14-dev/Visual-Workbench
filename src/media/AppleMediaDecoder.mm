#import <AVFoundation/AVFoundation.h>
#import <AudioToolbox/AudioToolbox.h>
#import <CoreMedia/CoreMedia.h>
#import <CoreVideo/CoreVideo.h>
#import <Foundation/Foundation.h>

#include "DecoderInterfaces.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <limits>
#include <memory>
#include <mutex>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace {
constexpr std::uint32_t kAudioSampleRate = 44100;
constexpr std::uint16_t kAudioChannels = 2;
constexpr std::uint16_t kAudioBits = 16;
constexpr std::uint16_t kAudioBlockAlign = kAudioChannels * (kAudioBits / 8);
constexpr std::uint32_t kAudioBytesPerSecond = kAudioSampleRate * kAudioBlockAlign;
constexpr std::uint64_t kMaxWavData =
    static_cast<std::uint64_t>(std::numeric_limits<std::uint32_t>::max()) - 36u;

std::string errorText(NSError* error, char const* fallback) {
    if (!error) return fallback;
    const char* text = error.localizedDescription.UTF8String;
    return text ? std::string(text) : std::string(fallback);
}

NSURL* fileURL(std::filesystem::path const& path) {
    const auto utf8 = path.u8string();
    NSString* nativePath = [[NSString alloc] initWithBytes:utf8.data()
                                                     length:utf8.size()
                                                   encoding:NSUTF8StringEncoding];
    if (!nativePath) return nil;
    return [NSURL fileURLWithPath:nativePath];
}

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
    out.write(reinterpret_cast<char const*>(&kAudioChannels), sizeof(kAudioChannels));
    out.write(reinterpret_cast<char const*>(&kAudioSampleRate), sizeof(kAudioSampleRate));
    out.write(reinterpret_cast<char const*>(&kAudioBytesPerSecond), sizeof(kAudioBytesPerSecond));
    out.write(reinterpret_cast<char const*>(&kAudioBlockAlign), sizeof(kAudioBlockAlign));
    out.write(reinterpret_cast<char const*>(&kAudioBits), sizeof(kAudioBits));
    out.write("data", 4);
    out.write(reinterpret_cast<char const*>(&dataBytes), sizeof(dataBytes));
    return static_cast<bool>(out);
}

bool waitUntil(std::atomic<bool> const& running, std::chrono::steady_clock::time_point target) {
    using namespace std::chrono_literals;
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

AVAssetReader* createVideoReader(AVURLAsset* asset, AVAssetReaderTrackOutput** output, NSError** error) {
    NSArray<AVAssetTrack*>* tracks = [asset tracksWithMediaType:AVMediaTypeVideo];
    if (tracks.count == 0) return nil;

    AVAssetReader* reader = [[AVAssetReader alloc] initWithAsset:asset error:error];
    if (!reader) return nil;

    NSDictionary* settings = @{
        (__bridge id)kCVPixelBufferPixelFormatTypeKey: @(kCVPixelFormatType_32BGRA),
    };
    AVAssetReaderTrackOutput* trackOutput =
        [[AVAssetReaderTrackOutput alloc] initWithTrack:tracks.firstObject outputSettings:settings];
    trackOutput.alwaysCopiesSampleData = NO;
    if (![reader canAddOutput:trackOutput]) return nil;
    [reader addOutput:trackOutput];
    if (![reader startReading]) {
        if (error) *error = reader.error;
        return nil;
    }
    *output = trackOutput;
    return reader;
}

AVAssetReader* createAudioReader(AVURLAsset* asset, AVAssetReaderTrackOutput** output, NSError** error) {
    NSArray<AVAssetTrack*>* tracks = [asset tracksWithMediaType:AVMediaTypeAudio];
    if (tracks.count == 0) return nil;

    AVAssetReader* reader = [[AVAssetReader alloc] initWithAsset:asset error:error];
    if (!reader) return nil;

    NSDictionary* settings = @{
        AVFormatIDKey: @(kAudioFormatLinearPCM),
        AVSampleRateKey: @(kAudioSampleRate),
        AVNumberOfChannelsKey: @(kAudioChannels),
        AVLinearPCMBitDepthKey: @(kAudioBits),
        AVLinearPCMIsFloatKey: @NO,
        AVLinearPCMIsBigEndianKey: @NO,
        AVLinearPCMIsNonInterleaved: @NO,
    };
    AVAssetReaderTrackOutput* trackOutput =
        [[AVAssetReaderTrackOutput alloc] initWithTrack:tracks.firstObject outputSettings:settings];
    trackOutput.alwaysCopiesSampleData = NO;
    if (![reader canAddOutput:trackOutput]) return nil;
    [reader addOutput:trackOutput];
    if (![reader startReading]) {
        if (error) *error = reader.error;
        return nil;
    }
    *output = trackOutput;
    return reader;
}

bool convertBGRA(CVPixelBufferRef pixelBuffer, VideoFrameRGBA& frame, std::string& error) {
    const auto width = CVPixelBufferGetWidth(pixelBuffer);
    const auto height = CVPixelBufferGetHeight(pixelBuffer);
    if (width == 0 || height == 0 || width > 8192 || height > 8192 ||
        static_cast<std::uint64_t>(width) * height > 20000000ull) {
        error = "The video dimensions are too large for a menu background.";
        return false;
    }
    if (CVPixelBufferGetPixelFormatType(pixelBuffer) != kCVPixelFormatType_32BGRA) {
        error = "AVFoundation returned an unsupported video pixel format.";
        return false;
    }

    const auto status = CVPixelBufferLockBaseAddress(pixelBuffer, kCVPixelBufferLock_ReadOnly);
    if (status != kCVReturnSuccess) {
        error = "Could not lock the decoded video frame's pixel buffer.";
        return false;
    }
    auto* source = static_cast<std::uint8_t*>(CVPixelBufferGetBaseAddress(pixelBuffer));
    const auto stride = CVPixelBufferGetBytesPerRow(pixelBuffer);
    if (!source || stride < width * 4) {
        CVPixelBufferUnlockBaseAddress(pixelBuffer, kCVPixelBufferLock_ReadOnly);
        error = "AVFoundation returned an invalid video frame stride.";
        return false;
    }

    frame.width = static_cast<std::uint32_t>(width);
    frame.height = static_cast<std::uint32_t>(height);
    frame.pixels.resize(static_cast<std::size_t>(width) * height * 4);
    for (std::size_t y = 0; y < height; ++y) {
        auto const* input = source + y * stride;
        auto* output = frame.pixels.data() + y * width * 4;
        for (std::size_t x = 0; x < width; ++x) {
            output[x * 4 + 0] = input[x * 4 + 2];
            output[x * 4 + 1] = input[x * 4 + 1];
            output[x * 4 + 2] = input[x * 4 + 0];
            output[x * 4 + 3] = input[x * 4 + 3];
        }
    }
    CVPixelBufferUnlockBaseAddress(pixelBuffer, kCVPixelBufferLock_ReadOnly);
    return true;
}

class AppleVideoDecoder final : public VideoDecoder {
public:
    ~AppleVideoDecoder() override { stop(); }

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
        m_worker = std::thread(&AppleVideoDecoder::run, this);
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
    void setError(std::string text) {
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_error = std::move(text);
        }
        m_running.store(false);
    }

    void publish(VideoFrameRGBA&& frame) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_latest = std::move(frame);
        m_hasLatest = true;
    }

    void run() {
        @autoreleasepool {
            NSURL* url = fileURL(m_file);
            if (!url) {
                setError("The selected video path is not valid UTF-8.");
                m_finished.store(true);
                return;
            }
            AVURLAsset* asset = [AVURLAsset URLAssetWithURL:url options:@{
                AVURLAssetPreferPreciseDurationAndTimingKey: @YES,
            }];
            if ([asset tracksWithMediaType:AVMediaTypeVideo].count == 0) {
                setError("The MP4 does not contain a readable video stream.");
                m_finished.store(true);
                return;
            }

            while (m_running.load()) {
                NSError* readerError = nil;
                AVAssetReaderTrackOutput* output = nil;
                AVAssetReader* reader = createVideoReader(asset, &output, &readerError);
                if (!reader || !output) {
                    setError(errorText(readerError, "AVFoundation could not open the selected video."));
                    break;
                }

                bool haveClock = false;
                double firstTimestamp = 0.0;
                auto wallStart = std::chrono::steady_clock::now();
                double lastPublished = -1.0;
                bool sawFrame = false;
                while (m_running.load()) {
                    CMSampleBufferRef sample = [output copyNextSampleBuffer];
                    if (!sample) {
                        if (reader.status == AVAssetReaderStatusCompleted) {
                            if (!sawFrame) {
                                setError("No video frames were found in the selected MP4.");
                                break;
                            }
                            if (!m_loop) {
                                m_running.store(false);
                                m_finished.store(true);
                            }
                            break;
                        }
                        if (reader.status == AVAssetReaderStatusCancelled && !m_running.load()) break;
                        setError(errorText(reader.error, "AVFoundation stopped decoding the background video."));
                        break;
                    }

                    const CMTime presentation = CMSampleBufferGetPresentationTimeStamp(sample);
                    double timestamp = CMTIME_IS_NUMERIC(presentation) ? CMTimeGetSeconds(presentation) : 0.0;
                    if (!std::isfinite(timestamp) || timestamp < 0.0) timestamp = 0.0;
                    if (lastPublished >= 0.0 && timestamp > lastPublished && timestamp - lastPublished < (1.0 / 30.0)) {
                        CFRelease(sample);
                        continue;
                    }
                    if (!haveClock) {
                        firstTimestamp = timestamp;
                        wallStart = std::chrono::steady_clock::now();
                        haveClock = true;
                    }
                    const double elapsed = std::max(0.0, timestamp - firstTimestamp);
                    if (!waitUntil(m_running, wallStart + std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                            std::chrono::duration<double>(elapsed)))) {
                        CFRelease(sample);
                        break;
                    }

                    CVPixelBufferRef pixelBuffer = CMSampleBufferGetImageBuffer(sample);
                    VideoFrameRGBA frame;
                    std::string conversionError;
                    const bool converted = pixelBuffer && convertBGRA(pixelBuffer, frame, conversionError);
                    CFRelease(sample);
                    if (!converted) {
                        setError(conversionError.empty() ? "AVFoundation returned a sample without a video frame." : conversionError);
                        break;
                    }
                    publish(std::move(frame));
                    sawFrame = true;
                    lastPublished = timestamp;
                }
                [reader cancelReading];
                if (!m_running.load() || !m_loop) break;
            }
            m_finished.store(true);
        }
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

class AppleAudioDecoder final : public AudioDecoder {
public:
    ~AppleAudioDecoder() override { stop(); }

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
        m_worker = std::thread(&AppleAudioDecoder::run, this);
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
    void setError(std::string text) {
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_error = std::move(text);
        }
        m_running.store(false);
    }

    void run() {
        @autoreleasepool {
            NSURL* url = fileURL(m_input);
            if (!url) {
                setError("The selected MP4 audio path is not valid UTF-8.");
                m_finished.store(true);
                return;
            }
            AVURLAsset* asset = [AVURLAsset URLAssetWithURL:url options:@{
                AVURLAssetPreferPreciseDurationAndTimingKey: @YES,
            }];
            if ([asset tracksWithMediaType:AVMediaTypeAudio].count == 0) {
                setError("The selected MP4 has no readable audio stream.");
                m_finished.store(true);
                return;
            }

            NSError* readerError = nil;
            AVAssetReaderTrackOutput* output = nil;
            AVAssetReader* reader = createAudioReader(asset, &output, &readerError);
            if (!reader || !output) {
                setError(errorText(readerError, "AVFoundation could not open the MP4 audio stream."));
                m_finished.store(true);
                return;
            }

            std::ofstream out(m_output, std::ios::binary | std::ios::trunc);
            if (!out || !writeWavHeader(out, 0)) {
                setError("Could not create the temporary MP4 audio file.");
                [reader cancelReading];
                out.close();
                m_finished.store(true);
                return;
            }

            std::uint64_t dataBytes = 0;
            bool reachedEnd = false;
            while (m_running.load()) {
                CMSampleBufferRef sample = [output copyNextSampleBuffer];
                if (!sample) {
                    if (reader.status == AVAssetReaderStatusCompleted) {
                        reachedEnd = true;
                        break;
                    }
                    if (reader.status == AVAssetReaderStatusCancelled && !m_running.load()) break;
                    setError(errorText(reader.error, "AVFoundation stopped decoding the MP4 audio."));
                    break;
                }

                CMBlockBufferRef block = CMSampleBufferGetDataBuffer(sample);
                const size_t length = block ? CMBlockBufferGetDataLength(block) : 0;
                if (!block || length == 0) {
                    CFRelease(sample);
                    continue;
                }
                if (dataBytes + length > kMaxWavData) {
                    CFRelease(sample);
                    setError("The extracted MP4 audio is too large for a temporary WAV file.");
                    break;
                }
                std::vector<std::uint8_t> bytes(length);
                const OSStatus copyStatus = CMBlockBufferCopyDataBytes(block, 0, length, bytes.data());
                CFRelease(sample);
                if (copyStatus != kCMBlockBufferNoErr) {
                    setError("Could not read decoded MP4 audio samples.");
                    break;
                }
                out.write(reinterpret_cast<char const*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
                if (!out) {
                    setError("Could not write the temporary MP4 audio file.");
                    break;
                }
                dataBytes += length;
            }

            const bool cancelled = !m_running.load() && !reachedEnd && getError().empty();
            if (getError().empty() && !cancelled && dataBytes == 0) {
                setError("No audio samples were found in the selected MP4.");
            }
            if (getError().empty() && !cancelled && dataBytes > 0 && dataBytes % kAudioBlockAlign != 0) {
                setError("AVFoundation returned an incomplete PCM audio frame.");
            }
            if (getError().empty() && !cancelled && dataBytes > 0 &&
                !writeWavHeader(out, static_cast<std::uint32_t>(dataBytes))) {
                setError("Could not finalize the temporary MP4 audio file.");
            }
            out.flush();
            if (!out && getError().empty() && !cancelled) {
                setError("Could not finish writing the temporary MP4 audio file.");
            }
            out.close();
            [reader cancelReading];

            if (cancelled || !getError().empty()) {
                std::error_code ec;
                std::filesystem::remove(m_output, ec);
            }
            m_finished.store(true);
        }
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

std::unique_ptr<VideoDecoder> createAppleVideoDecoder() {
    return std::make_unique<AppleVideoDecoder>();
}

std::unique_ptr<AudioDecoder> createAppleAudioDecoder() {
    return std::make_unique<AppleAudioDecoder>();
}
