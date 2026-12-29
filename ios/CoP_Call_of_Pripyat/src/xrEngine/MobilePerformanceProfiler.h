#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstddef>
#include <sstream>
#include <locale>
#include <iomanip>
namespace xrmobile {
struct FrameSample { double frameMs, simulationMs, renderWallMs, joinMs, pacingMs, renderWaitMs; };
class MobilePerformanceProfiler {
public:
    static constexpr std::size_t capacity = 2048;
    struct Summary { double fps, low1Fps, p99Ms; };
    void reset() noexcept { next_ = count_ = 0; }
    void push(FrameSample sample) noexcept {
        if (!std::isfinite(sample.frameMs) || sample.frameMs <= 0) return;
        for (double value : {sample.simulationMs, sample.renderWallMs, sample.joinMs, sample.pacingMs, sample.renderWaitMs})
            if (!std::isfinite(value) || value < 0) return;
        samples_[next_] = sample;
        next_ = (next_ + 1) % capacity;
        if (count_ < capacity) ++count_;
    }
    std::size_t size() const noexcept { return count_; }
    FrameSample at(std::size_t i) const noexcept {
        if (i >= count_) return {};
        return samples_[(next_ + capacity - count_ + i) % capacity];
    }
    Summary summary() const {
        if (!count_) return {};
        std::array<double, capacity> sorted{};
        double total = 0;
        for (std::size_t i = 0; i < count_; ++i) {
            sorted[i] = at(i).frameMs;
            total += sorted[i];
        }
        std::sort(sorted.begin(), sorted.begin() + count_);
        const std::size_t tail = (count_ + 99) / 100;
        double slow = 0;
        for (std::size_t i = count_ - tail; i < count_; ++i) slow += sorted[i];
        return {1000.0 * count_ / total, 1000.0 * tail / slow,
            sorted[(99 * count_ + 99) / 100 - 1]};
    }
    // Owner thread only; export outside the measured interval.
    bool writeCsv(std::FILE* out) const {
        if (!out || std::fputs("frame_ms,simulation_ms,render_wall_ms,join_ms,pacing_ms,render_wait_ms\n", out) < 0) return false;
        for (std::size_t i = 0; i < count_; ++i) {
            const auto v = at(i);
            std::ostringstream line;
            line.imbue(std::locale::classic());
            line << std::fixed << std::setprecision(6) << v.frameMs << ',' << v.simulationMs << ','
                 << v.renderWallMs << ',' << v.joinMs << ',' << v.pacingMs << ',' << v.renderWaitMs << '\n';
            if (std::fputs(line.str().c_str(), out) < 0) return false;
        }
        return std::fflush(out) == 0;
    }
private:
    std::array<FrameSample, capacity> samples_{};
    std::size_t next_ = 0, count_ = 0;
};
}
