#include "donya/audio/audio_buffer.h"
#include "donya/audio/audio_decoder.h"
#include "donya/audio/audio_engine.h"

#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>
#include <thread>
#include <vector>

namespace {

void appendU16(QByteArray& data, std::uint16_t value)
{
    data.append(static_cast<char>(value & 0xff));
    data.append(static_cast<char>((value >> 8) & 0xff));
}

void appendU32(QByteArray& data, std::uint32_t value)
{
    for (int shift = 0; shift < 32; shift += 8) {
        data.append(static_cast<char>((value >> shift) & 0xff));
    }
}

QString writePcmWave(const QString& path)
{
    constexpr std::uint32_t sampleRate = 44'100;
    constexpr std::uint16_t channels = 1;
    constexpr std::uint16_t bitsPerSample = 16;
    constexpr std::uint32_t frameCount = sampleRate / 10;
    constexpr std::uint32_t dataSize = frameCount * channels * bitsPerSample / 8;

    QByteArray wave;
    wave.append("RIFF", 4);
    appendU32(wave, 36 + dataSize);
    wave.append("WAVEfmt ", 8);
    appendU32(wave, 16);
    appendU16(wave, 1);
    appendU16(wave, channels);
    appendU32(wave, sampleRate);
    appendU32(wave, sampleRate * channels * bitsPerSample / 8);
    appendU16(wave, channels * bitsPerSample / 8);
    appendU16(wave, bitsPerSample);
    wave.append("data", 4);
    appendU32(wave, dataSize);
    for (std::uint32_t i = 0; i < frameCount; ++i) {
        const auto sample = static_cast<std::int16_t>((i % 80) * 400 - 15'800);
        appendU16(wave, static_cast<std::uint16_t>(sample));
    }

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return {};
    }
    if (file.write(wave) != wave.size()) {
        return {};
    }
    return path;
}

QAudioFormat targetFormat()
{
    QAudioFormat format;
    format.setSampleRate(48'000);
    format.setChannelCount(2);
    format.setSampleFormat(QAudioFormat::Int16);
    return format;
}

} // namespace

TEST_CASE("audio PCM buffer handles empty, full, partial, and wraparound operations")
{
    donya::audio::AudioBuffer buffer(4);
    CHECK(buffer.available() == 0);

    const std::array first{
        std::byte{1}, std::byte{2}, std::byte{3}, std::byte{4}, std::byte{5}
    };
    CHECK(buffer.write(first) == 4);
    CHECK(buffer.available() == 4);
    CHECK(buffer.write(first) == 0);

    std::array<std::byte, 3> partial{};
    CHECK(buffer.read(partial) == 3);
    CHECK((partial == std::array{std::byte{1}, std::byte{2}, std::byte{3}}));
    CHECK(buffer.write(std::span(first).subspan(4, 1)) == 1);

    std::array<std::byte, 2> remaining{};
    CHECK(buffer.read(remaining) == 2);
    CHECK((remaining == std::array{std::byte{4}, std::byte{5}}));
    CHECK(buffer.available() == 0);
    buffer.clear();
    CHECK(buffer.available() == 0);
}

TEST_CASE("audio PCM buffer preserves data across concurrent producer and consumer operations")
{
    constexpr std::size_t byteCount = 200'000;
    std::vector<std::byte> expected(byteCount);
    for (std::size_t i = 0; i < byteCount; ++i) {
        expected[i] = static_cast<std::byte>(i % 251);
    }

    donya::audio::AudioBuffer buffer(1024);
    std::vector<std::byte> actual(byteCount);
    std::jthread producer([&] {
        std::size_t offset = 0;
        while (offset < expected.size()) {
            const std::size_t written = buffer.write(
                std::span<const std::byte>(expected).subspan(offset));
            offset += written;
            if (written == 0) {
                std::this_thread::yield();
            }
        }
    });
    std::size_t offset = 0;
    while (offset < actual.size()) {
        const std::size_t read = buffer.read(
            std::span<std::byte>(actual).subspan(offset, 97));
        offset += read;
        if (read == 0) {
            std::this_thread::yield();
        }
    }
    producer.join();
    CHECK(actual == expected);
}

TEST_CASE("audio decoder probes and converts a PCM wave stream")
{
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const QString filePath = writePcmWave(directory.filePath(QStringLiteral("tone.wav")));
    REQUIRE_FALSE(filePath.isEmpty());

    donya::audio::AudioDecoder decoder;
    donya::audio::AudioInfo info;
    donya::audio::AudioError error;
    REQUIRE(decoder.open(filePath, targetFormat(), info, error));
    CHECK(info.durationMs == 100);
    CHECK(info.sampleRate == 44'100);
    CHECK(info.channels == 1);
    CHECK(info.codecName == QStringLiteral("pcm_s16le"));

    std::atomic_bool cancelled{false};
    QByteArray pcm;
    REQUIRE(decoder.decode(cancelled, [&pcm](std::span<const std::byte> bytes) {
        pcm.append(reinterpret_cast<const char*>(bytes.data()),
            static_cast<qsizetype>(bytes.size()));
        return true;
    }, error));
    CHECK(pcm.size() >= 18'000);
    CHECK(pcm.size() <= 20'000);
}

TEST_CASE("audio decoder seeks using stream timestamps and resumes PCM conversion")
{
    const QString filePath = QString::fromUtf8(DONYA_AUDIO_FIXTURE_DIR)
        + QStringLiteral("/sample.wav");
    donya::audio::AudioDecoder decoder;
    donya::audio::AudioInfo info;
    donya::audio::AudioError error;
    REQUIRE(decoder.open(filePath, targetFormat(), info, error));
    REQUIRE(decoder.seek(100, error));

    std::atomic_bool cancelled{false};
    std::size_t decodedBytes = 0;
    REQUIRE(decoder.decode(cancelled, [&decodedBytes](std::span<const std::byte> bytes) {
        decodedBytes += bytes.size();
        return true;
    }, error));
    CHECK(decodedBytes > 0);
    CHECK(decodedBytes < 60'000);
}

TEST_CASE("audio decoder supports the committed initial-format fixtures")
{
    const std::array fixtures{
        QStringLiteral("sample.flac"),
        QStringLiteral("sample.mp3"),
        QStringLiteral("sample.wav"),
        QStringLiteral("sample-aac.m4a"),
        QStringLiteral("sample-alac.m4a"),
        QStringLiteral("sample.ogg")
    };

    for (const QString& fixture : fixtures) {
        CAPTURE(fixture);
        donya::audio::AudioDecoder decoder;
        donya::audio::AudioInfo info;
        donya::audio::AudioError error;
        const QString filePath = QString::fromUtf8(DONYA_AUDIO_FIXTURE_DIR)
            + QLatin1Char('/') + fixture;
        REQUIRE(decoder.open(filePath, targetFormat(), info, error));
        CHECK(info.durationMs > 0);
        CHECK(info.sampleRate == 44'100);
        CHECK(info.channels == 2);

        std::atomic_bool cancelled{false};
        std::size_t decodedBytes = 0;
        REQUIRE(decoder.decode(cancelled, [&decodedBytes](std::span<const std::byte> bytes) {
            decodedBytes += bytes.size();
            return true;
        }, error));
        CHECK(decodedBytes > 0);
    }
}

TEST_CASE("audio engine validates controls in idle state without requiring an output device")
{
    int argc = 0;
    char* argv[] = {nullptr};
    QCoreApplication application(argc, argv);
    donya::audio::AudioEngine engine;

    CHECK(engine.state() == donya::audio::PlaybackState::Idle);
    const auto playError = engine.play();
    REQUIRE(playError.has_value());
    CHECK(playError->code == donya::audio::AudioErrorCode::InvalidPlaybackState);

    CHECK_FALSE(engine.stop().has_value());
    CHECK_FALSE(engine.setVolume(0.5).has_value());
    const auto volumeError = engine.setVolume(1.1);
    REQUIRE(volumeError.has_value());
    CHECK(volumeError->code == donya::audio::AudioErrorCode::InvalidVolume);
    CHECK(engine.state() == donya::audio::PlaybackState::Idle);
}

TEST_CASE("audio decoder reports missing, empty, and non-audio media")
{
    QTemporaryDir directory;
    REQUIRE(directory.isValid());

    donya::audio::AudioDecoder decoder;
    donya::audio::AudioInfo info;
    donya::audio::AudioError error;
    CHECK_FALSE(decoder.open(
        directory.filePath(QStringLiteral("missing.wav")), targetFormat(), info, error));
    CHECK(error.code == donya::audio::AudioErrorCode::FileNotFound);

    const QString emptyPath = directory.filePath(QStringLiteral("empty.wav"));
    QFile emptyFile(emptyPath);
    REQUIRE(emptyFile.open(QIODevice::WriteOnly));
    emptyFile.close();
    CHECK_FALSE(decoder.open(emptyPath, targetFormat(), info, error));
    CHECK(error.code == donya::audio::AudioErrorCode::UnsupportedContainer);

    const QString imagePath = directory.filePath(QStringLiteral("image.ppm"));
    QFile imageFile(imagePath);
    REQUIRE(imageFile.open(QIODevice::WriteOnly));
    REQUIRE(imageFile.write("P6\n1 1\n255\n", 11) == 11);
    const char pixel[] = {0, 0, 0};
    REQUIRE(imageFile.write(pixel, sizeof(pixel)) == sizeof(pixel));
    imageFile.close();
    CHECK_FALSE(decoder.open(imagePath, targetFormat(), info, error));
    CHECK(error.code == donya::audio::AudioErrorCode::MissingAudioStream);
}
