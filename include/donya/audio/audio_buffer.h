#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>
#include <atomic>

namespace donya::audio {

class AudioBuffer final {
public:
    explicit AudioBuffer(std::size_t capacityBytes);

    [[nodiscard]] std::size_t write(std::span<const std::byte> source) noexcept;
    [[nodiscard]] std::size_t read(std::span<std::byte> destination) noexcept;
    [[nodiscard]] std::size_t available() const noexcept;
    [[nodiscard]] std::size_t capacity() const noexcept;

    // Call only after both the producer and consumer have stopped.
    void clear() noexcept;

private:
    std::vector<std::byte> storage_;
    alignas(64) std::atomic<std::uint64_t> writeIndex_{0};
    alignas(64) std::atomic<std::uint64_t> readIndex_{0};
};

} // namespace donya::audio
