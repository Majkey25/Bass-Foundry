#pragma once
#include "Plugin.h"
#include <juce_dsp/juce_dsp.h>

namespace panel {
// All windowing, FFT and peak decay happen on the message thread.
class Spectrum {
    static constexpr int order = 12;
    juce::dsp::FFT fft{order};

  public:
    static constexpr int size = 1 << order;
    static constexpr float floorDb = -72.f;
    std::array<float, size / 2 + 1> levels{};

    Spectrum() { clear(); }

    void clear() {
        history.fill(0);
        levels.fill(floorDb);
        cursor = 0;
        emptyTicks = 4;
    }

    bool update(Foundry::Monitor &monitor) {
        const auto count = monitor.fifo.getNumReady();
        // A 4096-sample host block can span three display ticks at 44.1 kHz.
        // Hold the trace between blocks, then discard the stale FFT window.
        if (!count && emptyTicks < 4) {
            if (++emptyTicks < 4)
                return false;
            history.fill(0);
            cursor = 0;
        }
        if (count > 0) {
            emptyTicks = 0;
            {
                auto region = monitor.fifo.read(count);
                const auto *src = monitor.samples.getReadPointer(0);
                region.forEach([&](int index) {
                    history[cursor] = src[index];
                    cursor = (cursor + 1) % size;
                });
            }
            std::copy(history.begin() + cursor, history.end(), data.begin());
            std::copy_n(history.begin(), cursor, data.begin() + size - cursor);
            window.multiplyWithWindowingTable(data.data(), size);
            fft.performFrequencyOnlyForwardTransform(data.data(), true);
        }
        bool changed = false;
        for (size_t i = 1; i < levels.size(); ++i) {
            const float dB = count ? bf::db(data[i] * (2.f / size)) : floorDb;
            const float next = std::max({floorDb, dB, levels[i] - 2.4f});
            changed |= next != levels[i];
            levels[i] = next;
        }
        return changed;
    }

  private:
    juce::dsp::WindowingFunction<float> window{size, juce::dsp::WindowingFunction<float>::hann, true};
    std::array<float, size> history{};
    std::array<float, size * 2> data{};
    int cursor = 0, emptyTicks = 4;
};
} // namespace panel
