#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Engine.h"

class Foundry final : public juce::AudioProcessor {
  public:
    Foundry();
    using Tree = juce::AudioProcessorValueTreeState;
    using Param = juce::RangedAudioParameter;
    Tree state;
    struct Slot {
        bf::Engine engine;
        std::array<Param *, bf::Count> params{};
        std::array<std::atomic<float> *, bf::Count> raw{};
        bf::Values values() const noexcept;
    };
    Slot slot[2];
    // One audio writer, one editor reader. A slow editor drops display data only.
    struct Monitor {
        std::atomic<bool> enabled{false};
        juce::AbstractFifo fifo{16385};
        juce::AudioBuffer<float> samples{1, fifo.getTotalSize()};
        void push(const float *l, const float *r, int count) noexcept {
            if (!enabled.load(std::memory_order_relaxed))
                return;
            auto region = fifo.write(count);
            auto *dest = samples.getWritePointer(0);
            int i = 0;
            region.forEach([&](int pos) noexcept {
                dest[pos] = r ? .5f * (l[i] + r[i]) : l[i];
                ++i;
            });
        }
    } monitor;
    std::atomic<float> meters[3]{};
    // Display only. Rectify the selected input and the actual output, then
    // integrate at a fixed cadence independent of the host block length.
    struct VolumeUnits {
        static constexpr float reference = .12589254f; // -18 dBFS sine peak
        static constexpr int stride = 32;
        std::atomic<float> reading[2]{};
        std::atomic<unsigned> generation{0};
        void reset(double rate) noexcept {
            step = 1.f - std::exp(float(-stride / (.045 * rate)));
            pending = 0;
            for (int i = 0; i < 2; ++i) {
                sum[i] = stage[i] = position[i] = 0;
                reading[i].store(0);
            }
            ++generation;
        }
        void sample(float in, float left, float right) noexcept {
            sum[0] += std::abs(in);
            sum[1] += .5f * (std::abs(left) + std::abs(right));
            if (++pending != stride)
                return;
            pending = 0;
            for (int i = 0; i < 2; ++i) {
                // Mean absolute amplitude of a sine is 2/pi times its peak.
                stage[i] += step * (sum[i] * (bf::pi / (2 * stride * reference)) - stage[i]);
                position[i] += step * (stage[i] - position[i]);
                sum[i] = 0;
            }
        }
        void publish() noexcept {
            for (int i = 0; i < 2; ++i)
                reading[i].store(position[i], std::memory_order_relaxed);
            generation.fetch_add(1, std::memory_order_release);
        }

      private:
        float sum[2]{}, stage[2]{}, position[2]{}, step = 0;
        int pending = 0;
    } vu;
    std::atomic<float> *channel, *source, *bypass;
    juce::String label(int) const;
    int factoryIndex(int) const;
    bool isModified(int) const;
    void apply(int, const juce::String &, const bf::Values &, bool user = true);
    void factory(int, int);
    static juce::File library(int);
    juce::Result store(int, const juce::String &);
    juce::Result recall(int, const juce::File &);
    static void set(Param &, float);
    const juce::String getName() const override { return "Bass Foundry"; }
    void prepareToPlay(double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout &) const override;
    void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;
    double getTailLengthSeconds() const override { return 30; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    juce::AudioProcessorEditor *createEditor() override;
    bool hasEditor() const override { return true; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String &) override {}
    void getStateInformation(juce::MemoryBlock &) override;
    void setStateInformation(const void *, int) override;

  private:
    static Tree::ParameterLayout layout();
    float morph = 0, dry = 0, ramp = .002f;
    bool starting = true;
};
