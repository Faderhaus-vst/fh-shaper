#include "ShaperDsp.h"

void ShaperDsp::prepare (double sr, int, int)
{
    sampleRate = sr;
    drive.reset (sr, 0.02);
    dcAmount.reset (sr, 0.02);
    mix.reset (sr, 0.02);
    loopFade.reset (sr, 0.02);
    dcCoeff = (float) std::exp (-juce::MathConstants<double>::twoPi * 10.0 / sr);
    reset();
}

void ShaperDsp::reset()
{
    dcState[0] = dcState[1] = 0.0f;
    firstBlock = true;
}

void ShaperDsp::process (juce::AudioBuffer<float>& buffer, const Settings& s)
{
    auto target = s.curve;
    target.sanitise();

    drive.setTargetValue (juce::Decibels::decibelsToGain (juce::jlimit (0.0f, 36.0f, s.driveDb)));
    dcAmount.setTargetValue (s.dcFilter ? 1.0f : 0.0f);
    mix.setTargetValue (juce::jlimit (0.0f, 1.0f, s.mix));

    const int numCh = juce::jmin (2, buffer.getNumChannels());
    const int n = buffer.getNumSamples();

    // Loop-Modus wechselt mit 20 ms Überblendung
    const int loopMode = juce::jlimit (0, ShaperCurve::numLoopModes - 1, s.loopMode);
    if (firstBlock)
    {
        currentLoop = previousLoop = loopMode;
        loopFade.setCurrentAndTargetValue (1.0f);
    }
    else if (loopMode != currentLoop)
    {
        previousLoop = currentLoop;
        currentLoop = loopMode;
        loopFade.setCurrentAndTargetValue (0.0f);
        loopFade.setTargetValue (1.0f);
    }

    // Kurve gleitet blockweise zum Ziel (Zeitkonstante 20 ms); innerhalb des Blocks wird überblendet
    const auto start = current;
    if (firstBlock)
    {
        current = target;
        drive.setCurrentAndTargetValue (drive.getTargetValue());
        dcAmount.setCurrentAndTargetValue (dcAmount.getTargetValue());
        mix.setCurrentAndTargetValue (mix.getTargetValue());
    }
    else
    {
        const float a = 1.0f - (float) std::exp (-(double) n / (0.02 * sampleRate));
        float change = 0.0f;
        for (int k = 0; k < ShaperCurve::numNodes; ++k)
        {
            current.x[k] += a * (target.x[k] - current.x[k]);
            current.y[k] += a * (target.y[k] - current.y[k]);
            change = juce::jmax (change, std::abs (target.x[k] - current.x[k]), std::abs (target.y[k] - current.y[k]));
        }
        if (change < 1.0e-5f)
            current = target;
        current.sanitise();
    }
    const bool fading = ! firstBlock && std::memcmp (&start, &current, sizeof (ShaperCurve)) != 0;
    firstBlock = false;

    const float zeroStart = start (0.0f), zeroEnd = current (0.0f);

    for (int i = 0; i < n; ++i)
    {
        const float g = drive.getNextValue(), dc = dcAmount.getNextValue(), m = mix.getNextValue(), lf = loopFade.getNextValue();
        const float f = fading ? (float) (i + 1) / (float) n : 1.0f;

        auto shapeWith = [&] (int mode, float v)
        {
            const float w = ShaperCurve::wrapInput (v, mode);
            float y = current (w) - zeroEnd;
            if (fading)
                y = f * y + (1.0f - f) * (start (w) - zeroStart);
            return y;
        };

        for (int ch = 0; ch < numCh; ++ch)
        {
            const float in = buffer.getSample (ch, i);
            float y = shapeWith (currentLoop, g * in);
            if (lf < 1.0f)
                y = lf * y + (1.0f - lf) * shapeWith (previousLoop, g * in);

            // Gleichspannungsfilter: Tiefpass 10 Hz abziehen (Anteil weich ein-/ausblendbar)
            dcState[ch] = y + dcCoeff * (dcState[ch] - y);
            const float wet = y - dc * dcState[ch];

            buffer.setSample (ch, i, (1.0f - m) * in + m * wet);
        }
    }

    for (auto& st : dcState)
        if (std::abs (st) < 1.0e-20f) st = 0.0f;
}
