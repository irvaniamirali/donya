#include "donya/services/audio_service.h"

#include <QFileInfo>
#include <QJsonValue>

#include <cmath>
#include <limits>

namespace donya::services {
namespace {

ServiceResult failure(const QString& code, const QString& message)
{
    return {
        {},
        bridge::ProtocolError{code, message}
    };
}

ServiceResult audioFailure(const donya::audio::AudioError& error)
{
    return failure(donya::audio::errorCodeName(error.code), error.message);
}

QJsonObject audioStatePayload(const donya::audio::AudioEngine& engine)
{
    const donya::audio::AudioInfo info = engine.info();
    return {
        {QStringLiteral("state"), donya::audio::playbackStateName(engine.state())},
        {QStringLiteral("positionMs"), static_cast<double>(engine.positionMs())},
        {QStringLiteral("durationMs"), static_cast<double>(engine.durationMs())},
        {QStringLiteral("volume"), engine.volume()},
        {QStringLiteral("codec"), info.codecName},
        {QStringLiteral("sampleRate"), info.sampleRate},
        {QStringLiteral("channels"), info.channels}
    };
}

} // namespace

AudioService::AudioService(QObject* parent)
    : QObject(parent)
{
    connect(&engine_, &donya::audio::AudioEngine::stateChanged,
        this, &AudioService::publishState);
    connect(&engine_, &donya::audio::AudioEngine::positionChanged,
        this, [this](qint64 positionMs) {
            emit eventPublished(QStringLiteral("audio.positionChanged"), {
                {QStringLiteral("positionMs"), static_cast<double>(positionMs)}
            });
        });
    connect(&engine_, &donya::audio::AudioEngine::durationChanged,
        this, [this](qint64 durationMs) {
            emit eventPublished(QStringLiteral("audio.durationChanged"), {
                {QStringLiteral("durationMs"), static_cast<double>(durationMs)}
            });
        });
    connect(&engine_, &donya::audio::AudioEngine::errorOccurred,
        this, &AudioService::publishError);
}

ServiceResult AudioService::handle(const bridge::Request& request)
{
    const QString& method = request.method;
    if (method == QStringLiteral("audio.load")) {
        const QJsonValue value = request.payload.value(QStringLiteral("filePath"));
        if (!value.isString() || value.toString().trimmed().isEmpty()
            || value.toString().size() > 4096
            || !QFileInfo(value.toString()).isAbsolute()) {
            return failure(
                QStringLiteral("INVALID_FILE_PATH"),
                QStringLiteral("An absolute local media file path is required."));
        }
        if (const auto error = engine_.load(value.toString())) {
            return audioFailure(*error);
        }
        return {QJsonObject{{QStringLiteral("accepted"), true}}, std::nullopt};
    }

    if (method == QStringLiteral("audio.play")) {
        if (const auto error = engine_.play()) {
            return audioFailure(*error);
        }
        return {QJsonObject{{QStringLiteral("accepted"), true}}, std::nullopt};
    }
    if (method == QStringLiteral("audio.pause")) {
        if (const auto error = engine_.pause()) {
            return audioFailure(*error);
        }
        return {QJsonObject{{QStringLiteral("accepted"), true}}, std::nullopt};
    }
    if (method == QStringLiteral("audio.resume")) {
        if (const auto error = engine_.resume()) {
            return audioFailure(*error);
        }
        return {QJsonObject{{QStringLiteral("accepted"), true}}, std::nullopt};
    }
    if (method == QStringLiteral("audio.stop")) {
        if (const auto error = engine_.stop()) {
            return audioFailure(*error);
        }
        return {QJsonObject{{QStringLiteral("accepted"), true}}, std::nullopt};
    }
    if (method == QStringLiteral("audio.seek")) {
        const QJsonValue value = request.payload.value(QStringLiteral("positionMs"));
        if (!value.isDouble() || !std::isfinite(value.toDouble())
            || std::trunc(value.toDouble()) != value.toDouble()
            || static_cast<long double>(value.toDouble())
                > static_cast<long double>(std::numeric_limits<qint64>::max())
            || value.toDouble() < 0.0) {
            return failure(
                QStringLiteral("INVALID_SEEK_REQUEST"),
                QStringLiteral("positionMs must be a non-negative integer."));
        }
        if (const auto error = engine_.seek(static_cast<qint64>(value.toDouble()))) {
            return audioFailure(*error);
        }
        return {QJsonObject{{QStringLiteral("accepted"), true}}, std::nullopt};
    }
    if (method == QStringLiteral("audio.setVolume")) {
        const QJsonValue value = request.payload.value(QStringLiteral("volume"));
        if (!value.isDouble() || !std::isfinite(value.toDouble())
            || value.toDouble() < 0.0 || value.toDouble() > 1.0) {
            return failure(
                QStringLiteral("INVALID_VOLUME"),
                QStringLiteral("volume must be a finite number between 0 and 1."));
        }
        if (const auto error = engine_.setVolume(value.toDouble())) {
            return audioFailure(*error);
        }
        return {
            QJsonObject{{QStringLiteral("volume"), engine_.volume()}},
            std::nullopt
        };
    }
    if (method == QStringLiteral("audio.getState")) {
        return {audioStatePayload(engine_), std::nullopt};
    }

    return failure(
        QStringLiteral("UNSUPPORTED_METHOD"),
        QStringLiteral("The requested audio method is not supported."));
}

void AudioService::publishState(donya::audio::PlaybackState state)
{
    QJsonObject payload = audioStatePayload(engine_);
    payload.insert(QStringLiteral("state"), donya::audio::playbackStateName(state));
    emit eventPublished(QStringLiteral("audio.stateChanged"), std::move(payload));
}

void AudioService::publishError(const donya::audio::AudioError& error)
{
    emit eventPublished(QStringLiteral("audio.error"), {
        {QStringLiteral("code"), donya::audio::errorCodeName(error.code)},
        {QStringLiteral("message"), error.message},
        {QStringLiteral("ffmpegErrorCode"), error.ffmpegErrorCode}
    });
}

} // namespace donya::services
