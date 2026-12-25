#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

/** Kennlinie aus 5 Punkten (der erste bei x = -1, der letzte bei x = +1), glatt verbunden (kubisch, Hermite).
    Eingänge außerhalb von -1..1 werden auf die Endpunkte begrenzt (vorher legt der Loop-Modus fest, wie sie
    in den Bereich kommen: halten, wiederholen oder spiegeln). Standard: die Diagonale (unverändert, wie die Referenz). */
struct ShaperCurve
{
    static constexpr int numNodes = 5;
    static constexpr float minGap = 0.02f;

    enum LoopMode { hold = 0, loop, mirror, numLoopModes };

    /** Eingang in den Bereich -1..1 bringen. */
    static float wrapInput (float v, int mode) noexcept
    {
        if (std::abs (v) <= 1.0f)
            return v;
        if (mode == loop)       // Sägezahn: über +1 geht es bei -1 weiter
            return v - 2.0f * std::floor ((v + 1.0f) * 0.5f);
        if (mode == mirror)     // Dreieck: an den Enden gespiegelt
        {
            const float p = v + 1.0f - 4.0f * std::floor ((v + 1.0f) * 0.25f);   // 0..4
            return p < 2.0f ? p - 1.0f : 3.0f - p;
        }
        return v;               // halten: wird in operator() begrenzt
    }

    float x[numNodes] { -1.0f, -0.5f, 0.0f, 0.5f, 1.0f };
    float y[numNodes] { -1.0f, -0.5f, 0.0f, 0.5f, 1.0f };

    /** Punkte ordnen: Enden fest bei -1/+1, innere mit Mindestabstand, y in -1..1. */
    void sanitise() noexcept
    {
        x[0] = -1.0f;
        x[numNodes - 1] = 1.0f;
        for (int i = 1; i < numNodes - 1; ++i)
            x[i] = juce::jlimit (x[i - 1] + minGap, 1.0f - (float) (numNodes - 1 - i) * minGap, x[i]);
        for (auto& v : y)
            v = juce::jlimit (-1.0f, 1.0f, v);
        updateTangents();
    }

    void updateTangents() noexcept
    {
        m[0] = (y[1] - y[0]) / (x[1] - x[0]);
        m[numNodes - 1] = (y[numNodes - 1] - y[numNodes - 2]) / (x[numNodes - 1] - x[numNodes - 2]);
        for (int i = 1; i < numNodes - 1; ++i)
            m[i] = (y[i + 1] - y[i - 1]) / (x[i + 1] - x[i - 1]);
    }

    float operator() (float in) const noexcept
    {
        const float v = juce::jlimit (-1.0f, 1.0f, in);
        int k = 0;
        while (k < numNodes - 2 && v > x[k + 1])
            ++k;
        const float h = x[k + 1] - x[k];
        const float t = (v - x[k]) / h, t2 = t * t, t3 = t2 * t;
        return (2.0f * t3 - 3.0f * t2 + 1.0f) * y[k] + (t3 - 2.0f * t2 + t) * h * m[k]
             + (-2.0f * t3 + 3.0f * t2) * y[k + 1] + (t3 - t2) * h * m[k + 1];
    }

    float m[numNodes] { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };
};

/** DSP von FH Shaper: Drive -> eigene Kennlinie -> optional Gleichspannungsfilter -> Mix.
    Ausgang = Kurve(Drive * x) - Kurve(0): Stille bleibt still, auch wenn die Kurve nicht durch 0 geht.
    Ohne Latenz, ohne Oversampling. Kurvenänderungen gleiten (~20 ms), alle Regler geglättet. */
class ShaperDsp
{
public:
    struct Settings
    {
        ShaperCurve curve;
        float driveDb = 0.0f;     // 0..36 dB
        bool dcFilter = true;     // Hochpass 10 Hz gegen Gleichanteil unsymmetrischer Kurven
        float mix = 1.0f;         // 0..1
        int loopMode = ShaperCurve::hold;
    };

    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void reset();

    /** Verarbeitet den Block an Ort und Stelle. Einstellungen werden pro Block übernommen und geglättet. */
    void process (juce::AudioBuffer<float>&, const Settings&);

private:
    double sampleRate = 44100.0;
    ShaperCurve current;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> drive { 1.0f };
    juce::SmoothedValue<float> dcAmount { 1.0f }, mix { 1.0f };
    float dcCoeff = 0.0f, dcState[2] {};
    juce::SmoothedValue<float> loopFade { 1.0f };
    int currentLoop = ShaperCurve::hold, previousLoop = ShaperCurve::hold;
    bool firstBlock = true;
};
