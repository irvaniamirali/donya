#pragma once

#include "donya/audio/audio_types.h"

#include <atomic>
#include <cstddef>
#include <functional>
#include <memory>
#include <span>

namespace donya::audio {

class AudioDecoder final {
public:
    AudioDecoder();
    ~AudioDecoder();

    AudioDecoder(const AudioDecoder&) = delete;
    AudioDecoder& operator=(const AudioDecoder&) = delete;

    [[nodiscard]] bool open(
        const QString& filePath,
        const QAudioFormat& outputFormat,
        AudioInfo& info,
        AudioError& error);
    [[nodiscard]] bool seek(qint64 positionMs, AudioError& error);
    [[nodiscard]] bool decode(
        const std::atomic_bool& cancelled,
        const std::function<bool(std::span<const std::byte>)>& consumePcm,
        AudioError& error);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace donya::audio
