#include "PbPlugin.h"
#include "ShaperDsp.h"

using namespace juce;

namespace
{
    const ShaperCurve defaultCurve;

    String xId (int k) { return "x" + String (k); }
    String yId (int k) { return "y" + String (k); }
    bool hasX (int k) { return k > 0 && k < ShaperCurve::numNodes - 1; }   // Enden liegen fest bei -1 / +1
}

/** FH Shaper: Kurve (in der Anzeige ziehen), Drive, DC-Filter, Mix - ohne Latenz. */
class ShaperProcessor : public pb::Processor
{
public:
    ShaperProcessor() : pb::Processor (createLayout()) {}

    static pb::Layout createLayout()
    {
        pb::Layout layout;
        layout.add (pb::floatParam ("drive", "param.drive", 0.0f, 36.0f, 0.0f, "dB", 0.0f, 1));
        layout.add (pb::boolParam ("dc", "param.dc", true));
        layout.add (pb::percentParam ("mix", "param.mix", 1.0f));
        for (int k = 0; k < ShaperCurve::numNodes; ++k)
        {
            if (hasX (k))
                layout.add (pb::floatParam (xId (k), "param." + xId (k), -1.0f, 1.0f, defaultCurve.x[k], {}, 0.0f, 2));
            layout.add (pb::floatParam (yId (k), "param." + yId (k), -1.0f, 1.0f, defaultCurve.y[k], {}, 0.0f, 2));
        }
        // hinten angehängt, damit gespeicherte Zustände weiter laden
        layout.add (pb::choiceParam ("loop", "param.loop", { "choice.loop.hold", "choice.loop.repeat", "choice.loop.mirror" }, ShaperCurve::hold));
        return layout;
    }

    StringArray getEditorParameters() const override { return { "drive", "loop", "dc", "mix" }; }
    std::unique_ptr<Component> createDisplay() override;
    Colour getPluginColour() const override { return Colour (0xFFF59E0B); }
    // Werks-Presets: je Kategorie von sanft bis extrem. Nur Abweichungen vom Standard
    // (Drive 0 dB, Loop Halten, DC-Filter an, Mix 100 %, Kurve gerade mit Punkten bei -1, -0,5, 0, 0,5, 1).
    // x1..x3 = Eingang der inneren Punkte, y0..y4 = Ausgang aller fünf. Loop: 0 Halten, 1 Wiederholen, 2 Spiegeln.
    std::vector<pb::Preset> getFactoryPresets() const override
    {
        return {
            { "Sättigung", "Weich runden",            { { "y1", -0.7f }, { "y3", 0.7f } } },
            { "Sättigung", "Röhrig schief",           { { "drive", 4 }, { "y0", -0.7f }, { "y1", -0.45f }, { "y3", 0.65f } } },
            { "Sättigung", "Dicht",                   { { "x1", -0.35f }, { "y1", -0.7f }, { "x3", 0.35f }, { "y3", 0.7f } } },

            { "Verzerrung", "Übernahme",              { { "drive", 9 }, { "y1", -0.2f }, { "y3", 0.2f } } },
            { "Verzerrung", "Harte Kante",            { { "y0", -0.45f }, { "x1", -0.2f }, { "y1", -0.4f }, { "x3", 0.2f }, { "y3", 0.4f }, { "y4", 0.45f } } },

            { "Kreativ", "Gleichrichten",             { { "drive", 9 }, { "y0", 1 }, { "y1", 0.5f } } },
            { "Kreativ", "Falten",                    { { "drive", 24 }, { "loop", 2 }, { "y0", -0.35f }, { "y1", -0.175f }, { "y3", 0.175f }, { "y4", 0.35f } } },
            { "Kreativ", "Sägezahn-Wickel",           { { "drive", 24 }, { "loop", 1 }, { "y0", -0.5f }, { "y1", -0.25f }, { "y3", 0.25f }, { "y4", 0.5f }, { "mix", 70 } } },
            { "Kreativ", "Zick-Zack",                 { { "drive", 18 }, { "loop", 2 }, { "y0", -0.28f }, { "y1", 0.28f }, { "y3", -0.28f }, { "y4", 0.28f } } },
        };
    }
    Point<int> getEditorSize() const override { return { 560, 400 }; }

    void prepareDsp (double newSampleRate, int maxBlockSize, int numChannels) override
    {
        dsp.prepare (newSampleRate, maxBlockSize, numChannels);
    }

    void resetDsp() override { dsp.reset(); }

    void processDsp (AudioBuffer<float>& buffer) override
    {
        ShaperDsp::Settings s;
        s.curve = curve();
        s.driveDb = param ("drive");
        s.dcFilter = param ("dc") > 0.5f;
        s.mix = param ("mix");
        s.loopMode = (int) param ("loop");
        dsp.process (buffer, s);
    }

    ShaperCurve curve() const
    {
        ShaperCurve c;
        for (int k = 0; k < ShaperCurve::numNodes; ++k)
        {
            if (hasX (k))
                c.x[k] = param (xId (k));
            c.y[k] = param (yId (k));
        }
        c.sanitise();
        return c;
    }

    void setNode (int k, float x, float y)
    {
        auto set = [this] (const String& id, float v)
        {
            if (auto* p = params.getParameter (id))
                p->setValueNotifyingHost (p->convertTo0to1 (v));
        };
        if (hasX (k))
            set (xId (k), x);
        set (yId (k), y);
    }

    void gesture (int k, bool begin)
    {
        for (const auto& id : { xId (k), yId (k) })
            if ((id.startsWith ("y") || hasX (k)))
                if (auto* p = params.getParameter (id))
                    begin ? p->beginChangeGesture() : p->endChangeGesture();
    }

private:
    ShaperDsp dsp;
};

/** Anzeige: die Kennlinie zum Ziehen. Punkte verschieben, Doppelklick setzt einen Punkt zurück. */
class ShaperDisplay : public pb::Display, public SettableTooltipClient, private Timer
{
public:
    explicit ShaperDisplay (ShaperProcessor& p) : processor (p)
    {
        setTitle ("Curve");
        pb::setTooltipKey (*this, "tip.curve");
        startTimerHz (30);
    }

    void paintBackground (Graphics& g, Rectangle<float> area, const ds::AluTheme& t, Colour) override
    {
        auto plot = plotArea();
        for (int i = 0; i <= 4; ++i)
        {
            const float v = -1.0f + 0.5f * (float) i;
            g.setColour (i == 2 ? t.gridStrong : t.grid);
            g.fillRect (Rectangle<float> (plot.getX(), toScreen ({ 0.0f, v }).y, plot.getWidth(), 1.0f));
            g.fillRect (Rectangle<float> (toScreen ({ v, 0.0f }).x, plot.getY(), 1.0f, plot.getHeight()));
        }
        g.setColour (t.reference);
        g.drawLine (Line<float> (toScreen ({ -1.0f, -1.0f }), toScreen ({ 1.0f, 1.0f })), 1.0f);

        g.setColour (t.scale);
        g.setFont (ds::alu::scaleFont());
        auto labels = area.reduced (12.0f, 8.0f);
        g.drawText (pb::tr ("label.curve"), labels.withHeight (14.0f), Justification::topLeft);
        g.drawText (pb::tr ("label.inOut"), labels.withHeight (14.0f), Justification::topRight);
    }

    void paintContent (Graphics& g, Rectangle<float>, const ds::AluTheme& t, Colour pc) override
    {
        const auto c = processor.curve();
        Path path;
        constexpr int points = 300;
        for (int i = 0; i <= points; ++i)
        {
            const float x = -1.0f + 2.0f * (float) i / points;
            const auto pt = toScreen ({ x, jlimit (-1.1f, 1.1f, c (x)) });
            i == 0 ? path.startNewSubPath (pt) : path.lineTo (pt);
        }
        ds::alu::strokeGlow (g, path, pc, 2.0f, 2.2f);

        for (int k = 0; k < ShaperCurve::numNodes; ++k)
        {
            const auto pt = toScreen ({ c.x[k], c.y[k] });
            if (k == dragging || k == hovered)
            {
                g.setColour (pc.withAlpha (0.22f));   // Hover/Ziehen: Hof um den Griff
                g.fillEllipse (Rectangle<float> (20.0f, 20.0f).withCentre (pt));
            }
            ds::alu::drawHandle (g, pt, pc, t);
        }

        // Statuszeile unten links in pc, 11 px SemiBold, Großbuchstaben: Loop-Modus (Soll-Bild)
        if (auto* loop = dynamic_cast<AudioParameterChoice*> (processor.params.getParameter ("loop")))
        {
            drawStatus (g, wellArea(), pb::tr ("param.loop") + String::fromUTF8 (" · ") + pb::tr (loop->choices[loop->getIndex()]),
                        Justification::bottomLeft);
        }
    }

    void mouseMove (const MouseEvent& e) override
    {
        const int k = nodeAt (e.position);
        if (k != hovered)
        {
            hovered = k;
            setMouseCursor (k >= 0 ? MouseCursor::DraggingHandCursor : MouseCursor::NormalCursor);
            repaint();
        }
    }

    void mouseExit (const MouseEvent&) override { hovered = -1; repaint(); }

    void mouseDown (const MouseEvent& e) override
    {
        dragging = nodeAt (e.position);
        if (dragging >= 0)
            processor.gesture (dragging, true);
    }

    void mouseDrag (const MouseEvent& e) override
    {
        if (dragging < 0)
            return;
        const auto v = fromScreen (e.position);
        const auto c = processor.curve();
        const float lo = dragging > 0 ? c.x[dragging - 1] + ShaperCurve::minGap : -1.0f;
        const float hi = dragging < ShaperCurve::numNodes - 1 ? c.x[dragging + 1] - ShaperCurve::minGap : 1.0f;
        processor.setNode (dragging, jlimit (lo, hi, v.x), jlimit (-1.0f, 1.0f, v.y));
        repaint();
    }

    void mouseUp (const MouseEvent&) override
    {
        if (dragging >= 0)
            processor.gesture (dragging, false);
        dragging = -1;
    }

    void mouseDoubleClick (const MouseEvent& e) override
    {
        const int k = nodeAt (e.position);
        if (k < 0)
            return;
        processor.gesture (k, true);
        processor.setNode (k, defaultCurve.x[k], defaultCurve.y[k]);
        processor.gesture (k, false);
        repaint();
    }

private:
    Rectangle<float> plotArea() const
    {
        // quadratisch, mittig, über die volle Höhe der Mulde (Schema 7a, Soll-Bild)
        const auto area = wellArea().reduced (0.0f, 12.0f);
        const float side = jmin (area.getHeight(), area.getWidth());
        return Rectangle<float> (side, side).withCentre (area.getCentre());
    }

    Point<float> toScreen (Point<float> v) const
    {
        const auto p = plotArea();
        return { p.getCentreX() + v.x * p.getWidth() * 0.5f, p.getCentreY() - v.y * p.getHeight() * 0.5f };
    }

    Point<float> fromScreen (Point<float> s) const
    {
        const auto p = plotArea();
        return { (s.x - p.getCentreX()) / (p.getWidth() * 0.5f), (p.getCentreY() - s.y) / (p.getHeight() * 0.5f) };
    }

    int nodeAt (Point<float> pos) const
    {
        const auto c = processor.curve();
        int best = -1;
        float bestDist = 12.0f;
        for (int k = 0; k < ShaperCurve::numNodes; ++k)
        {
            const float d = toScreen ({ c.x[k], c.y[k] }).getDistanceFrom (pos);
            if (d < bestDist)
            {
                bestDist = d;
                best = k;
            }
        }
        return best;
    }

    void timerCallback() override
    {
        if (dragging < 0)
            repaint();   // Automation aus dem Host nachziehen
    }

    ShaperProcessor& processor;
    int dragging = -1, hovered = -1;
};

std::unique_ptr<Component> ShaperProcessor::createDisplay() { return std::make_unique<ShaperDisplay> (*this); }

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ShaperProcessor(); }
