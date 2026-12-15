#include "DecoderInterfaces.hpp"

#include <memory>

#if defined(_WIN32)
#include "WinAudioDecoder.hpp"
#include "WinVideoDecoder.hpp"
#elif defined(__APPLE__)
std::unique_ptr<VideoDecoder> createAppleVideoDecoder();
std::unique_ptr<AudioDecoder> createAppleAudioDecoder();
#elif defined(__ANDROID__)
std::unique_ptr<VideoDecoder> createAndroidVideoDecoder();
std::unique_ptr<AudioDecoder> createAndroidAudioDecoder();
#endif

std::unique_ptr<VideoDecoder> createVideoDecoder() {
#if defined(_WIN32)
    return std::make_unique<WinVideoDecoder>();
#elif defined(__APPLE__)
    return createAppleVideoDecoder();
#elif defined(__ANDROID__)
    return createAndroidVideoDecoder();
#else
    return nullptr;
#endif
}

std::unique_ptr<AudioDecoder> createAudioDecoder() {
#if defined(_WIN32)
    return std::make_unique<WinAudioDecoder>();
#elif defined(__APPLE__)
    return createAppleAudioDecoder();
#elif defined(__ANDROID__)
    return createAndroidAudioDecoder();
#else
    return nullptr;
#endif
}
