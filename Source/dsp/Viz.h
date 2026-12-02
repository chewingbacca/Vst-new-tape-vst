// Lock-free audio -> UI bridge.
#pragma once
#include "Util.h"

namespace qs
{
struct GrainEvent
{
    uint8_t stream = 0;
    uint8_t flags = 0;       // bit0: bounce repeat, bit1: split droplet, bit2: reverse
    float pitch = 0.0f;      // semitones at grain end
    float pan = 0.0f;        // -1..1
    float gain = 0.0f;       // linear
    float lengthSec = 0.0f;
    float position = 0.0f;   // 0..1 of buffer age
};

/// Single-producer single-consumer ring of grain events (drops when full).
class GrainEventQueue
{
public:
    static constexpr uint32_t kSize = 1024;
    void push (const GrainEvent& e) noexcept
    {
        const uint32_t w = wr.load (std::memory_order_relaxed);
        const uint32_t next = (w + 1) & (kSize - 1);
        if (next == rd.load (std::memory_order_acquire)) return;
        buf[w] = e;
        wr.store (next, std::memory_order_release);
    }
    bool pop (GrainEvent& e) noexcept
    {
        const uint32_t r = rd.load (std::memory_order_relaxed);
        if (r == wr.load (std::memory_order_acquire)) return false;
        e = buf[r];
        rd.store ((r + 1) & (kSize - 1), std::memory_order_release);
        return true;
    }

private:
    std::array<GrainEvent, kSize> buf {};
    std::atomic<uint32_t> wr { 0 }, rd { 0 };
};

struct VizState
{
    std::atomic<float> blobX { 0 }, blobY { 0 };       // liquid position, -1..1
    std::atomic<float> blobVX { 0 }, blobVY { 0 };     // velocity
    std::atomic<float> wobbleX { 0 }, wobbleY { 0 };   // jelly displacement, roughly -1..1
    std::atomic<float> split[kNumStreams] {};          // 0 merged .. 1 fully split
    std::atomic<int> splitVoices[kNumStreams] {};
    std::atomic<float> streamLevel[kNumStreams] {};    // post-fader peak
    std::atomic<int> activeGrains { 0 };
    std::atomic<float> pulseGain { 1.0f };             // current pulse/duck gain
    std::atomic<float> beatPhase { 0 };                // 0..1 within a quarter note
    std::atomic<float> inLevel { 0 }, outLevelL { 0 }, outLevelR { 0 };
    std::atomic<float> limiterGR { 1.0f };             // gain reduction (1 = none)
    std::atomic<float> bufferFill { 0 };               // 0..1 how much of the buffer holds audio
    std::atomic<bool> frozen { false };
    std::atomic<float> bpm { 120.0f };
    GrainEventQueue events;
};

} // namespace qs
