#include "donya/audio/audio_buffer.h"

#include <algorithm>
#include <stdexcept>

namespace donya::audio {

AudioBuffer::AudioBuffer(std::size_t capacityBytes)
    : storage_(capacityBytes)
{
    if (capacityBytes == 0) {
        throw std::invalid_argument("AudioBuffer capacity must be positive.");
    }
}

std::size_t AudioBuffer::write(std::span<const std::byte> source) noexcept
{
    const std::uint64_t writeIndex = writeIndex_.load(std::memory_order_relaxed);
    const std::uint64_t readIndex = readIndex_.load(std::memory_order_acquire);
    const std::size_t used = static_cast<std::size_t>(writeIndex - readIndex);
    const std::size_t count = std::min(source.size(), storage_.size() - used);
    if (count == 0) {
        return 0;
    }
    const std::size_t offset = static_cast<std::size_t>(writeIndex % storage_.size());
    const std::size_t first = std::min(count, storage_.size() - offset);

    std::copy_n(source.data(), first, storage_.data() + offset);
    std::copy_n(source.data() + first, count - first, storage_.data());
    writeIndex_.store(writeIndex + count, std::memory_order_release);
    return count;
}

std::size_t AudioBuffer::read(std::span<std::byte> destination) noexcept
{
    const std::uint64_t readIndex = readIndex_.load(std::memory_order_relaxed);
    const std::uint64_t writeIndex = writeIndex_.load(std::memory_order_acquire);
    const std::size_t count = std::min(
        destination.size(), static_cast<std::size_t>(writeIndex - readIndex));
    if (count == 0) {
        return 0;
    }
    const std::size_t offset = static_cast<std::size_t>(readIndex % storage_.size());
    const std::size_t first = std::min(count, storage_.size() - offset);

    std::copy_n(storage_.data() + offset, first, destination.data());
    std::copy_n(storage_.data(), count - first, destination.data() + first);
    readIndex_.store(readIndex + count, std::memory_order_release);
    return count;
}

std::size_t AudioBuffer::available() const noexcept
{
    const std::uint64_t readIndex = readIndex_.load(std::memory_order_acquire);
    const std::uint64_t writeIndex = writeIndex_.load(std::memory_order_acquire);
    return static_cast<std::size_t>(writeIndex - readIndex);
}

std::size_t AudioBuffer::capacity() const noexcept
{
    return storage_.size();
}

void AudioBuffer::clear() noexcept
{
    readIndex_.store(0, std::memory_order_relaxed);
    writeIndex_.store(0, std::memory_order_relaxed);
}

} // namespace donya::audio
