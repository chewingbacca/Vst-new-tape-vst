// "Glitch & paste": a 16-step lane of beat-locked edits (repeat, reverse, tape-drop, gate)
// applied to a rolling capture of the synth's own output. Edits only ever read audio that has
// already been played, so the stage adds no latency; every edge is cross-faded.
#pragma once
#include "AmParams.h"
#include "dsp/Clock.h"

namespace am
{
using namespace qs;

class Glitch
{
public:
    void prepare (float sampleRate)
    {
        sr = sampleRate;
        size = nextPow2 ((int) (sr * 4.5f));
        mask = size - 1;
        for (auto& b : buf) b.assign ((size_t) size, 0.0f);
        xf = 1.0f / (0.003f * sr);
        reset();
    }

    void reset() noexcept
    {
        for (auto& b : buf) std::fill (b.begin(), b.end(), 0.0f);
        w = 0;
        cur = Reader(); old = Reader();
        dryGain = 1.0f;
        stepper.valid = false;
        currentType = 0; currentStep = -1;
    }

    int currentType = 0;      // for the UI
    int64_t currentStep = -1;

    void process (float* l, float* r, int n, const Clock& clock, const AmParams& p) noexcept
    {
        const double div = divisionBeats (p.glitchDivision);
        stepper.begin (clock.ppq, div, 0.0, clock.jumpCounter);
        stepLen = (float) (div / clock.ppqPerSample);
        ppqPerSample = clock.ppqPerSample;
        int pos = 0, off = 0;
        int64_t step = 0;
        while (stepper.pop (clock.ppq, clock.ppqPerSample, n, off, step))
        {
            run (l, r, pos, off, p.glitchMix);
            startStep (step, p);
            pos = off;
        }
        run (l, r, pos, n, p.glitchMix);
    }

private:
    struct Reader
    {
        int type = 0;
        int64_t start = 0;     // write index at the step start
        float len = 0.0f;      // repeat length in samples
        float total = 1.0f;    // step length in samples
        float t = 0.0f;
        float gain = 0.0f, target = 0.0f;
    };

    void startStep (int64_t step, const AmParams& p) noexcept
    {
        int idx = (int) (step % kSteps);
        if (idx < 0) idx += kSteps;
        int type = p.glitchOn ? clampv (p.glitchType[idx], 0, (int) GlitchType::count - 1) : 0;
        if (type != 0 && hashUni (hashKey (step, 0x61C7u)) >= p.glitchProb) type = 0;
        currentType = type; currentStep = step;

        old = cur;
        old.target = 0.0f;
        cur = Reader();
        cur.type = type;
        cur.start = w;
        cur.total = std::max (16.0f, stepLen);
        if (type == (int) GlitchType::repeat8)  cur.len = (float) (0.5 / ppqPerSample);
        if (type == (int) GlitchType::repeat16) cur.len = (float) (0.25 / ppqPerSample);
        if (type == (int) GlitchType::repeat32) cur.len = (float) (0.125 / ppqPerSample);
        cur.len = clampv (cur.len, 32.0f, (float) size * 0.45f);
        const bool reads = type != 0 && type != (int) GlitchType::gate;
        cur.target = reads ? 1.0f : 0.0f;
    }

    float readAt (int ch, double pos) const noexcept
    {
        const double fl = std::floor (pos);
        const int64_t i = (int64_t) fl;
        const float fr = (float) (pos - fl);
        const auto& b = buf[ch];
        return hermite4 (b[(size_t) ((i - 1) & mask)], b[(size_t) (i & mask)], b[(size_t) ((i + 1) & mask)], b[(size_t) ((i + 2) & mask)], fr);
    }

    void readerOut (Reader& rd, float& ol, float& orr) noexcept
    {
        float win = 1.0f;
        double pos = 0.0;
        switch ((GlitchType) rd.type)
        {
            case GlitchType::repeat8: case GlitchType::repeat16: case GlitchType::repeat32:
            {
                const float tm = std::fmod (rd.t, rd.len);
                const float f = std::min (0.002f * sr, rd.len * 0.25f);
                win = std::min (1.0f, std::min (tm / f, (rd.len - tm) / f));
                pos = (double) rd.start - (double) rd.len + (double) tm;
                break;
            }
            case GlitchType::reverse:
                pos = (double) rd.start - 1.0 - (double) rd.t;
                break;
            case GlitchType::drop:
            {
                const float u = std::min (rd.t, rd.total);
                pos = (double) rd.start + (double) (u - u * u / (2.0f * rd.total));   // rate falls 1 -> 0
                win = clampv ((rd.total - rd.t) / (0.25f * rd.total), 0.0f, 1.0f);
                break;
            }
            default: ol = orr = 0.0f; rd.t += 1.0f; return;
        }
        if (pos > (double) w - 3.0) pos = (double) w - 3.0;          // never read what is not written yet
        if (pos < (double) w - (double) size + 4.0) { ol = orr = 0.0f; rd.t += 1.0f; return; }
        ol = readAt (0, pos) * win;
        orr = readAt (1, pos) * win;
        rd.t += 1.0f;
    }

    static void slew (float& g, float target, float step) noexcept
    {
        if (g < target) g = std::min (target, g + step);
        else if (g > target) g = std::max (target, g - step);
    }

    void run (float* l, float* r, int from, int to, float mix) noexcept
    {
        for (int i = from; i < to; ++i)
        {
            const float dl = l[i], dr = r[i];
            buf[0][(size_t) (w & mask)] = dl;
            buf[1][(size_t) (w & mask)] = dr;

            float dryTarget = 1.0f;
            if (cur.type == (int) GlitchType::gate) { dryTarget = cur.t < cur.total * 0.5f ? 1.0f : 0.0f; cur.t += 1.0f; }
            else if (cur.type != 0) dryTarget = 0.0f;
            dryTarget = 1.0f - mix * (1.0f - dryTarget);
            slew (dryGain, dryTarget, xf);

            float ol = dl * dryGain, orr = dr * dryGain;
            if (cur.gain > 0.0f || cur.target > 0.0f)
            {
                slew (cur.gain, cur.target * mix, xf);
                float a, b;
                readerOut (cur, a, b);
                ol += a * cur.gain; orr += b * cur.gain;
            }
            if (old.gain > 0.0f)
            {
                slew (old.gain, 0.0f, xf);
                float a, b;
                readerOut (old, a, b);
                ol += a * old.gain; orr += b * old.gain;
            }
            l[i] = ol; r[i] = orr;
            ++w;
        }
    }

    float sr = 48000.0f, xf = 0.01f, stepLen = 1000.0f, dryGain = 1.0f;
    double ppqPerSample = 1.0e-4;
    std::vector<float> buf[2];
    int size = 0, mask = 0;
    int64_t w = 0;
    Reader cur, old;
    GridStepper stepper;
};

} // namespace am
