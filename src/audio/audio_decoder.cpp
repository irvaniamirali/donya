#include "donya/audio/audio_decoder.h"

#include <QFileInfo>

#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <limits>
#include <memory>
#include <vector>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/error.h>
#include <libavutil/mathematics.h>
#include <libavutil/samplefmt.h>
#include <libswresample/swresample.h>
}

namespace donya::audio {
namespace {

struct FormatDeleter {
    void operator()(AVFormatContext* context) const noexcept
    {
        avformat_close_input(&context);
    }
};

struct CodecDeleter {
    void operator()(AVCodecContext* context) const noexcept
    {
        avcodec_free_context(&context);
    }
};

struct PacketDeleter {
    void operator()(AVPacket* packet) const noexcept
    {
        av_packet_free(&packet);
    }
};

struct FrameDeleter {
    void operator()(AVFrame* frame) const noexcept
    {
        av_frame_free(&frame);
    }
};

struct ResamplerDeleter {
    void operator()(SwrContext* context) const noexcept
    {
        swr_free(&context);
    }
};

using FormatPtr = std::unique_ptr<AVFormatContext, FormatDeleter>;
using CodecPtr = std::unique_ptr<AVCodecContext, CodecDeleter>;
using PacketPtr = std::unique_ptr<AVPacket, PacketDeleter>;
using FramePtr = std::unique_ptr<AVFrame, FrameDeleter>;
using ResamplerPtr = std::unique_ptr<SwrContext, ResamplerDeleter>;

QString ffmpegMessage(int errorCode)
{
    char buffer[AV_ERROR_MAX_STRING_SIZE]{};
    av_strerror(errorCode, buffer, sizeof(buffer));
    return QString::fromUtf8(buffer);
}

AudioError ffmpegError(AudioErrorCode code, const QString& operation, int errorCode)
{
    return {
        code,
        QStringLiteral("%1: %2").arg(operation, ffmpegMessage(errorCode)),
        errorCode
    };
}

AVSampleFormat ffmpegSampleFormat(QAudioFormat::SampleFormat format)
{
    switch (format) {
    case QAudioFormat::UInt8: return AV_SAMPLE_FMT_U8;
    case QAudioFormat::Int16: return AV_SAMPLE_FMT_S16;
    case QAudioFormat::Int32: return AV_SAMPLE_FMT_S32;
    case QAudioFormat::Float: return AV_SAMPLE_FMT_FLT;
    case QAudioFormat::Unknown: break;
    default: break;
    }
    return AV_SAMPLE_FMT_NONE;
}

} // namespace

struct AudioDecoder::Impl {
    FormatPtr format;
    CodecPtr codec;
    PacketPtr packet;
    FramePtr frame;
    ResamplerPtr resampler;
    AVChannelLayout inputLayout{};
    int inputSampleRate = 0;
    AVSampleFormat inputSampleFormat = AV_SAMPLE_FMT_NONE;
    int streamIndex = -1;
    QAudioFormat outputFormat;
    AudioInfo info;

    ~Impl()
    {
        av_channel_layout_uninit(&inputLayout);
    }

    bool configureResampler(
        const AVFrame* decodedFrame,
        const std::atomic_bool& cancelled,
        const std::function<bool(std::span<const std::byte>)>& consumePcm,
        AudioError& error)
    {
        const int sampleRate = decodedFrame->sample_rate > 0
            ? decodedFrame->sample_rate
            : codec->sample_rate;
        const AVSampleFormat sampleFormat = static_cast<AVSampleFormat>(decodedFrame->format);
        const AVChannelLayout* frameLayout = decodedFrame->ch_layout.nb_channels > 0
            ? &decodedFrame->ch_layout
            : &codec->ch_layout;
        if (sampleRate <= 0 || sampleFormat == AV_SAMPLE_FMT_NONE
            || frameLayout->nb_channels <= 0
            || ffmpegSampleFormat(outputFormat.sampleFormat()) == AV_SAMPLE_FMT_NONE) {
            error = {
                AudioErrorCode::ResamplingFailed,
                QStringLiteral("The decoded audio frame has incomplete format information.")
            };
            return false;
        }

        const bool sameInput = resampler
            && sampleRate == inputSampleRate
            && sampleFormat == inputSampleFormat
            && av_channel_layout_compare(&inputLayout, frameLayout) == 0;
        if (sameInput) {
            return true;
        }

        if (resampler && !flushResampler(cancelled, consumePcm, error)) {
            return false;
        }

        resampler.reset();
        av_channel_layout_uninit(&inputLayout);
        const int copyResult = av_channel_layout_copy(&inputLayout, frameLayout);
        if (copyResult < 0) {
            error = ffmpegError(
                AudioErrorCode::ResamplingFailed,
                QStringLiteral("Could not copy the decoded channel layout"),
                copyResult);
            return false;
        }

        AVChannelLayout targetLayout{};
        av_channel_layout_default(&targetLayout, outputFormat.channelCount());
        SwrContext* rawResampler = nullptr;
        const int allocationResult = swr_alloc_set_opts2(
            &rawResampler,
            &targetLayout,
            ffmpegSampleFormat(outputFormat.sampleFormat()),
            outputFormat.sampleRate(),
            &inputLayout,
            sampleFormat,
            sampleRate,
            0,
            nullptr);
        av_channel_layout_uninit(&targetLayout);
        if (allocationResult < 0) {
            swr_free(&rawResampler);
            error = ffmpegError(
                AudioErrorCode::ResamplingFailed,
                QStringLiteral("Could not configure audio conversion"),
                allocationResult);
            return false;
        }

        resampler.reset(rawResampler);
        const int initializeResult = swr_init(resampler.get());
        if (initializeResult < 0) {
            error = ffmpegError(
                AudioErrorCode::ResamplingFailed,
                QStringLiteral("Could not initialize audio conversion"),
                initializeResult);
            resampler.reset();
            return false;
        }

        inputSampleRate = sampleRate;
        inputSampleFormat = sampleFormat;
        return true;
    }

    bool convertFrame(
        const AVFrame* decodedFrame,
        const std::atomic_bool& cancelled,
        const std::function<bool(std::span<const std::byte>)>& consumePcm,
        AudioError& error)
    {
        if (!configureResampler(decodedFrame, cancelled, consumePcm, error)) {
            return false;
        }

        const int outputCapacity = static_cast<int>(av_rescale_rnd(
            swr_get_delay(resampler.get(), inputSampleRate) + decodedFrame->nb_samples,
            outputFormat.sampleRate(),
            inputSampleRate,
            AV_ROUND_UP));
        if (outputCapacity <= 0) {
            return true;
        }

        const AVSampleFormat targetSampleFormat =
            ffmpegSampleFormat(outputFormat.sampleFormat());
        const int capacityBytes = av_samples_get_buffer_size(
            nullptr,
            outputFormat.channelCount(),
            outputCapacity,
            targetSampleFormat,
            1);
        if (capacityBytes < 0) {
            error = ffmpegError(
                AudioErrorCode::ResamplingFailed,
                QStringLiteral("Could not size the converted audio buffer"),
                capacityBytes);
            return false;
        }

        std::vector<std::byte> converted(static_cast<std::size_t>(capacityBytes));
        std::uint8_t* outputPlanes[] = {
            reinterpret_cast<std::uint8_t*>(converted.data())
        };
        const int convertedSamples = swr_convert(
            resampler.get(),
            outputPlanes,
            outputCapacity,
            const_cast<const std::uint8_t**>(decodedFrame->extended_data),
            decodedFrame->nb_samples);
        if (convertedSamples < 0) {
            error = ffmpegError(
                AudioErrorCode::ResamplingFailed,
                QStringLiteral("Could not convert decoded audio"),
                convertedSamples);
            return false;
        }

        const std::size_t outputBytes = static_cast<std::size_t>(convertedSamples)
            * static_cast<std::size_t>(outputFormat.bytesPerFrame());
        if (outputBytes == 0) {
            return true;
        }
        if (cancelled.load(std::memory_order_acquire)) {
            return false;
        }
        return consumePcm(std::span<const std::byte>(converted.data(), outputBytes));
    }

    bool flushResampler(
        const std::atomic_bool& cancelled,
        const std::function<bool(std::span<const std::byte>)>& consumePcm,
        AudioError& error)
    {
        if (!resampler) {
            return true;
        }

        while (!cancelled.load(std::memory_order_acquire)) {
            const int outputCapacity = std::max(swr_get_out_samples(resampler.get(), 0), 1);
            const int capacityBytes = av_samples_get_buffer_size(
                nullptr,
                outputFormat.channelCount(),
                outputCapacity,
                ffmpegSampleFormat(outputFormat.sampleFormat()),
                1);
            if (capacityBytes < 0) {
                error = ffmpegError(
                    AudioErrorCode::ResamplingFailed,
                    QStringLiteral("Could not size the resampler tail"),
                    capacityBytes);
                return false;
            }

            std::vector<std::byte> converted(static_cast<std::size_t>(capacityBytes));
            std::uint8_t* outputPlanes[] = {
                reinterpret_cast<std::uint8_t*>(converted.data())
            };
            const int convertedSamples = swr_convert(
                resampler.get(), outputPlanes, outputCapacity, nullptr, 0);
            if (convertedSamples < 0) {
                error = ffmpegError(
                    AudioErrorCode::ResamplingFailed,
                    QStringLiteral("Could not flush audio conversion"),
                    convertedSamples);
                return false;
            }
            if (convertedSamples == 0) {
                return true;
            }

            const std::size_t outputBytes = static_cast<std::size_t>(convertedSamples)
                * static_cast<std::size_t>(outputFormat.bytesPerFrame());
            if (!consumePcm(std::span<const std::byte>(converted.data(), outputBytes))) {
                return false;
            }
        }
        return false;
    }
};

AudioDecoder::AudioDecoder()
    : impl_(std::make_unique<Impl>())
{
}

AudioDecoder::~AudioDecoder() = default;

bool AudioDecoder::open(
    const QString& filePath,
    const QAudioFormat& outputFormat,
    AudioInfo& info,
    AudioError& error)
{
    if (filePath.trimmed().isEmpty()) {
        error = {AudioErrorCode::InvalidFilePath, QStringLiteral("A media file path is required.")};
        return false;
    }

    const QFileInfo fileInfo(filePath);
    if (!fileInfo.exists()) {
        error = {AudioErrorCode::FileNotFound, QStringLiteral("The selected media file was not found.")};
        return false;
    }
    if (!fileInfo.isFile()) {
        error = {AudioErrorCode::InvalidFilePath, QStringLiteral("The selected path is not a regular file.")};
        return false;
    }
    if (!fileInfo.isReadable()) {
        error = {AudioErrorCode::FileAccessDenied, QStringLiteral("The selected media file is not readable.")};
        return false;
    }
    if (!outputFormat.isValid() || outputFormat.bytesPerFrame() <= 0) {
        error = {
            AudioErrorCode::UnsupportedOutputFormat,
            QStringLiteral("The selected audio output format is invalid.")
        };
        return false;
    }

    impl_->outputFormat = outputFormat;
    AVFormatContext* rawFormat = nullptr;
    const QByteArray nativePath = fileInfo.absoluteFilePath().toUtf8();
    int result = avformat_open_input(&rawFormat, nativePath.constData(), nullptr, nullptr);
    if (result < 0) {
        if (result == AVERROR(ENOENT)) {
            error = ffmpegError(
                AudioErrorCode::FileNotFound,
                QStringLiteral("Could not open the media file"),
                result);
        } else if (result == AVERROR(EACCES)) {
            error = ffmpegError(
                AudioErrorCode::FileAccessDenied,
                QStringLiteral("Could not access the media file"),
                result);
        } else {
            error = ffmpegError(
                AudioErrorCode::UnsupportedContainer,
                QStringLiteral("Could not probe the media container"),
                result);
        }
        return false;
    }
    impl_->format.reset(rawFormat);

    result = avformat_find_stream_info(impl_->format.get(), nullptr);
    if (result < 0) {
        error = ffmpegError(
            AudioErrorCode::UnsupportedContainer,
            QStringLiteral("Could not read media stream information"),
            result);
        return false;
    }

    const AVCodec* decoder = nullptr;
    const int audioStream = av_find_best_stream(
        impl_->format.get(), AVMEDIA_TYPE_AUDIO, -1, -1, &decoder, 0);
    if (audioStream == AVERROR_STREAM_NOT_FOUND) {
        error = {
            AudioErrorCode::MissingAudioStream,
            QStringLiteral("The media file does not contain an audio stream."),
            audioStream
        };
        return false;
    }
    if (audioStream < 0) {
        error = ffmpegError(
            AudioErrorCode::UnsupportedCodec,
            QStringLiteral("Could not select an audio stream"),
            audioStream);
        return false;
    }
    if (!decoder) {
        error = {
            AudioErrorCode::UnsupportedCodec,
            QStringLiteral("No decoder is available for the audio stream codec.")
        };
        return false;
    }

    AVCodecContext* rawCodec = avcodec_alloc_context3(decoder);
    if (!rawCodec) {
        error = {
            AudioErrorCode::DecoderInitializationFailed,
            QStringLiteral("Could not allocate an audio decoder.")
        };
        return false;
    }
    impl_->codec.reset(rawCodec);

    result = avcodec_parameters_to_context(
        impl_->codec.get(), impl_->format->streams[audioStream]->codecpar);
    if (result < 0) {
        error = ffmpegError(
            AudioErrorCode::DecoderInitializationFailed,
            QStringLiteral("Could not configure the audio decoder"),
            result);
        return false;
    }
    result = avcodec_open2(impl_->codec.get(), decoder, nullptr);
    if (result < 0) {
        error = ffmpegError(
            AudioErrorCode::DecoderInitializationFailed,
            QStringLiteral("Could not initialize the audio decoder"),
            result);
        return false;
    }

    impl_->packet.reset(av_packet_alloc());
    impl_->frame.reset(av_frame_alloc());
    if (!impl_->packet || !impl_->frame) {
        error = {
            AudioErrorCode::DecoderInitializationFailed,
            QStringLiteral("Could not allocate FFmpeg packet and frame buffers.")
        };
        return false;
    }

    impl_->streamIndex = audioStream;
    impl_->info.durationMs = -1;
    const AVStream* stream = impl_->format->streams[audioStream];
    if (stream->duration != AV_NOPTS_VALUE && stream->duration >= 0) {
        impl_->info.durationMs = av_rescale_q(
            stream->duration, stream->time_base, AVRational{1, 1000});
    } else if (impl_->format->duration != AV_NOPTS_VALUE
        && impl_->format->duration >= 0) {
        impl_->info.durationMs = av_rescale_q(
            impl_->format->duration, AV_TIME_BASE_Q, AVRational{1, 1000});
    }
    impl_->info.sampleRate = impl_->codec->sample_rate;
    impl_->info.channels = impl_->codec->ch_layout.nb_channels;
    impl_->info.codecName = QString::fromLatin1(avcodec_get_name(decoder->id));
    impl_->info.outputFormat = outputFormat;
    info = impl_->info;
    return true;
}

bool AudioDecoder::seek(qint64 positionMs, AudioError& error)
{
    if (!impl_->format || impl_->streamIndex < 0 || positionMs < 0) {
        error = {
            AudioErrorCode::InvalidSeekRequest,
            QStringLiteral("The requested playback position is invalid.")
        };
        return false;
    }

    const AVStream* stream = impl_->format->streams[impl_->streamIndex];
    const std::int64_t timestamp = av_rescale_q(
        positionMs, AVRational{1, 1000}, stream->time_base);
    const int result = avformat_seek_file(
        impl_->format.get(),
        impl_->streamIndex,
        std::numeric_limits<std::int64_t>::min(),
        timestamp,
        timestamp,
        AVSEEK_FLAG_BACKWARD);
    if (result < 0) {
        error = ffmpegError(
            AudioErrorCode::InvalidSeekRequest,
            QStringLiteral("Could not seek to the requested playback position"),
            result);
        return false;
    }

    avformat_flush(impl_->format.get());
    avcodec_flush_buffers(impl_->codec.get());
    impl_->resampler.reset();
    av_channel_layout_uninit(&impl_->inputLayout);
    impl_->inputSampleRate = 0;
    impl_->inputSampleFormat = AV_SAMPLE_FMT_NONE;
    return true;
}

bool AudioDecoder::decode(
    const std::atomic_bool& cancelled,
    const std::function<bool(std::span<const std::byte>)>& consumePcm,
    AudioError& error)
{
    const auto receiveFrames = [&]() -> int {
        while (!cancelled.load(std::memory_order_acquire)) {
            const int result = avcodec_receive_frame(impl_->codec.get(), impl_->frame.get());
            if (result == AVERROR(EAGAIN) || result == AVERROR_EOF) {
                return result;
            }
            if (result < 0) {
                error = ffmpegError(
                    AudioErrorCode::DecodingFailed,
                    QStringLiteral("Could not decode an audio frame"),
                    result);
                return result;
            }
            const bool converted = impl_->convertFrame(
                impl_->frame.get(), cancelled, consumePcm, error);
            av_frame_unref(impl_->frame.get());
            if (!converted) {
                return cancelled.load(std::memory_order_acquire) ? AVERROR_EXIT : AVERROR(EINVAL);
            }
        }
        return AVERROR_EXIT;
    };

    while (!cancelled.load(std::memory_order_acquire)) {
        const int readResult = av_read_frame(impl_->format.get(), impl_->packet.get());
        if (readResult == AVERROR_EOF) {
            break;
        }
        if (readResult < 0) {
            error = ffmpegError(
                AudioErrorCode::DemuxingFailed,
                QStringLiteral("Could not read the next media packet"),
                readResult);
            return false;
        }

        if (impl_->packet->stream_index != impl_->streamIndex) {
            av_packet_unref(impl_->packet.get());
            continue;
        }

        int sendResult = avcodec_send_packet(impl_->codec.get(), impl_->packet.get());
        if (sendResult == AVERROR(EAGAIN)) {
            const int receiveResult = receiveFrames();
            if (receiveResult != AVERROR(EAGAIN)) {
                av_packet_unref(impl_->packet.get());
                if (cancelled.load(std::memory_order_acquire)) {
                    return false;
                }
                if (receiveResult < 0) {
                    return false;
                }
            }
            sendResult = avcodec_send_packet(impl_->codec.get(), impl_->packet.get());
        }
        av_packet_unref(impl_->packet.get());
        if (sendResult < 0) {
            error = ffmpegError(
                AudioErrorCode::DecodingFailed,
                QStringLiteral("Could not submit an audio packet to the decoder"),
                sendResult);
            return false;
        }

        const int receiveResult = receiveFrames();
        if (receiveResult != AVERROR(EAGAIN)) {
            if (cancelled.load(std::memory_order_acquire)) {
                return false;
            }
            if (receiveResult < 0) {
                return false;
            }
        }
    }

    if (cancelled.load(std::memory_order_acquire)) {
        return false;
    }

    int flushResult = avcodec_send_packet(impl_->codec.get(), nullptr);
    if (flushResult == AVERROR(EAGAIN)) {
        const int receiveResult = receiveFrames();
        if (receiveResult < 0 && receiveResult != AVERROR_EOF
            && receiveResult != AVERROR(EAGAIN)) {
            return false;
        }
        flushResult = avcodec_send_packet(impl_->codec.get(), nullptr);
    }
    if (flushResult < 0 && flushResult != AVERROR_EOF) {
        error = ffmpegError(
            AudioErrorCode::DecodingFailed,
            QStringLiteral("Could not flush the audio decoder"),
            flushResult);
        return false;
    }

    const int receiveResult = receiveFrames();
    if (receiveResult < 0 && receiveResult != AVERROR_EOF
        && receiveResult != AVERROR(EAGAIN)) {
        return false;
    }
    return !cancelled.load(std::memory_order_acquire)
        && impl_->flushResampler(cancelled, consumePcm, error);
}

} // namespace donya::audio
