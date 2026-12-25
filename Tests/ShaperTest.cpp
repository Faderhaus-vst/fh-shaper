// Messprogramm für FH Shaper - läuft im Release-CI, Release nur wenn alles grün ist.
#include "ShaperDsp.h"
#include "PbTest.h"

using namespace pbtest;

int main()
{
    Report r ("FH Shaper");
    constexpr double sr = 48000.0;

    auto make = [&] { auto d = std::make_unique<ShaperDsp>(); d->prepare (sr, 512, 2); return d; };
    auto identity = []
    {
        ShaperCurve c;
        for (int k = 0; k < ShaperCurve::numNodes; ++k)
            c.y[k] = c.x[k];
        return c;
    };
    auto constant = [&] (float v, double seconds = 0.2)
    {
        auto b = silence (seconds, sr);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < b.getNumSamples(); ++i)
                b.setSample (ch, i, v);
        return b;
    };
    auto mean = [] (const Buffer& b, int start, int len)
    {
        double s = 0.0;
        for (int i = start; i < start + len; ++i)
            s += b.getSample (0, i);
        return (float) (s / len);
    };

    // Gerade Kurve, 0 dB: Signal unverändert, Latenz 0
    {
        ShaperDsp::Settings s;
        s.curve = identity();
        s.dcFilter = false;
        auto x = sine (1000.0, 0.5, sr, 0.5f);
        const auto original = x;
        make()->process (x, s);
        float diff = 0.0f;
        for (int i = 0; i < x.getNumSamples(); ++i)
            diff = juce::jmax (diff, std::abs (x.getSample (0, i) - original.getSample (0, i)));
        r.check (diff < 1.0e-5f, "gerade Kurve: Signal unverändert (Abweichung " + fmt (diff, 7) + ")");

        auto imp = impulse (1024, 100);
        make()->process (imp, s);
        r.check (indexOfPeak (imp) == 100, "Latenz 0 Samples");
    }

    // Standardkurve trifft ihre Punkte exakt: 0,5 -> 0,75; mit +6 dB Drive schon 0,25 -> 0,75; über 1 -> Endpunkt
    {
        ShaperDsp::Settings s;
        s.dcFilter = false;
        s.curve.y[1] = -0.75f;   // S-Kurve
        s.curve.y[3] = 0.75f;
        auto a = constant (0.5f);
        make()->process (a, s);
        auto b = constant (0.25f);
        s.driveDb = 6.0206f;
        make()->process (b, s);
        auto c = constant (-3.0f);
        make()->process (c, s);
        const float va = a.getSample (0, 5000), vb = b.getSample (1, 5000), vc = c.getSample (0, 5000);
        r.check (near (va, 0.75f, 1.0e-4f), "Punkt (0,5 -> 0,75) getroffen: " + fmt (va, 4));
        r.check (near (vb, 0.75f, 1.0e-3f), "Drive +6 dB: 0,25 -> 0,75: " + fmt (vb, 4));
        r.check (near (vc, -1.0f, 1.0e-4f), "Eingang -3 wird auf den Endpunkt -1 begrenzt: " + fmt (vc, 4));
    }

    // Standardwerte: 1 kHz bei -18 dBFS bleibt gleich laut (Referenz -0,2 dB; vorher +4 dB)
    {
        auto x = sine (1000.0, 1.0, sr, juce::Decibels::decibelsToGain (-18.0f));
        make()->process (x, ShaperDsp::Settings {});
        const float gain = toDb (magnitudeAt (x, 1000.0, sr, 0, 12000, 36000)) + 18.0f;
        r.check (std::abs (gain) < 0.3f, "Standardwerte, -18 dBFS: " + fmt (gain, 2) + " dB (soll 0 +-0,3)");
    }

    // Loop-Modus: Eingang 1,5 bei gerader Kurve -> Halten 1,0 / Wiederholen -0,5 / Spiegeln 0,5
    {
        const float expected[] = { 1.0f, -0.5f, 0.5f };
        const char* names[] = { "Halten", "Wiederholen", "Spiegeln" };
        for (int mode = 0; mode < ShaperCurve::numLoopModes; ++mode)
        {
            ShaperDsp::Settings s;
            s.dcFilter = false;
            s.loopMode = mode;
            auto x = constant (1.5f);
            make()->process (x, s);
            const float v = x.getSample (0, 5000);
            r.check (near (v, expected[mode], 1.0e-4f), juce::String ("Loop ") + names[mode] + ": 1,5 -> " + fmt (v, 4));
        }

        // Wechsel des Loop-Modus wird überblendet
        auto dsp = make();
        ShaperDsp::Settings s;
        s.dcFilter = false;
        s.driveDb = 6.0f;
        auto x = sine (100.0, 0.4, sr, 0.9f);
        Buffer first (x.getArrayOfWritePointers(), 2, 0, 5000), second (x.getArrayOfWritePointers(), 2, 5000, x.getNumSamples() - 5000);
        dsp->process (first, s);
        s.loopMode = ShaperCurve::mirror;
        dsp->process (second, s);
        float worst = 0.0f;
        for (int i = 5001; i < 5000 + 960; ++i)   // nur die Überblendung (danach hat Spiegeln eigene Knicke)
            worst = juce::jmax (worst, std::abs (x.getSample (0, i) - x.getSample (0, i - 1)));
        r.check (worst < 0.1f, "Loop-Wechsel überblendet (größter Schritt " + fmt (worst, 4) + ")");
    }

    // Unsymmetrische Kurve: Stille bleibt still; DC-Filter entfernt den Gleichanteil, ohne Filter bleibt er
    {
        ShaperDsp::Settings s;
        s.curve.y[0] = 0.3f;   // negative Hälfte flach: Einweggleichrichter-artig
        s.curve.y[1] = 0.3f;
        s.curve.y[2] = 0.3f;   // Kurve geht nicht durch 0
        s.curve.y[3] = 1.0f;   // positive Hälfte steil
        s.curve.y[4] = 1.0f;
        auto q = silence (0.5, sr);
        make()->process (q, s);
        r.check (peak (q) < 1.0e-7f, "Kurve nicht durch 0: Stille bleibt still");

        auto withDc = sine (200.0, 2.0, sr, 0.8f), without = withDc;
        make()->process (withDc, s);
        s.dcFilter = false;
        make()->process (without, s);
        const float mOn = mean (withDc, 48000, 48000), mOff = mean (without, 48000, 48000);
        r.check (std::abs (mOn) < 0.002f && std::abs (mOff) > 0.05f,
                 "DC-Filter: Gleichanteil " + fmt (mOn, 4) + " (ohne Filter " + fmt (mOff, 3) + ")");
    }

    // Kurve springt (Punkt 4: 0,75 -> -0,75): gleitet ohne Knackser
    {
        auto dsp = make();
        ShaperDsp::Settings s;
        s.dcFilter = false;
        auto x = sine (200.0, 0.4, sr, 0.8f);
        for (int start = 0; start < x.getNumSamples(); start += 256)
        {
            Buffer block (x.getArrayOfWritePointers(), 2, start, juce::jmin (256, x.getNumSamples() - start));
            s.curve.y[3] = start < 9600 ? 0.75f : -0.75f;
            dsp->process (block, s);
        }
        const float natural = (float) (juce::MathConstants<double>::twoPi * 200.0 / sr * 0.8 * 2.0);
        r.check (maxStep (x) < 3.0f * natural, "Kurvenänderung ohne Sprung (größter Schritt " + fmt (maxStep (x), 4) + ")");
    }

    // Mix 0: unverändert; extreme Kurve und lautes Rauschen: keine ungültigen Werte
    {
        ShaperDsp::Settings s;
        s.mix = 0.0f;
        s.driveDb = 36.0f;
        auto x = noise (0.5, sr, 0.5f);
        const auto original = x;
        make()->process (x, s);
        float diff = 0.0f;
        for (int i = 0; i < x.getNumSamples(); ++i)
            diff = juce::jmax (diff, std::abs (x.getSample (1, i) - original.getSample (1, i)));
        r.check (diff < 1.0e-7f, "Mix 0 %: Signal unverändert");

        ShaperDsp::Settings e;
        for (int k = 0; k < ShaperCurve::numNodes; ++k)
        {
            e.curve.x[k] = 0.0f;   // alle Punkte übereinander -> wird geordnet
            e.curve.y[k] = (k % 2 == 0) ? 1.0f : -1.0f;
        }
        e.driveDb = 36.0f;
        auto loud = noise (0.5, sr, 1.0f);
        make()->process (loud, e);
        r.check (allFinite (loud) && peak (loud) < 4.0f, "Zickzack-Kurve, +36 dB: keine ungültigen Werte (Spitze " + fmt (peak (loud)) + ")");
    }

    return r.finish();
}
