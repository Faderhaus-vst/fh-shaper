// FH Shaper: Wörterbuch Englisch/Deutsch (Schlüssel, Englisch, Deutsch). Anleitung: FH Kit\I18N.md.
// Preset-Namen: Schlüssel = bisheriger deutscher Name (steht so in gespeicherten Projekten), nie ändern.
#include "PbI18n.h"

const pb::i18n::Table& pb::i18n::pluginStrings()
{
    static const Table table {
        // Parameter (Host und Editor). x1..x3 = Eingang der inneren Punkte, y0..y4 = Ausgang aller fünf.
        { "param.drive", "Drive",       "Drive" },
        { "param.dc",    "DC Filter",   "DC-Filter" },
        { "param.mix",   "Mix",         "Mix" },
        { "param.loop",  "Loop",        "Loop" },
        { "param.y0",    "Point 1 Out", "Punkt 1 Aus" },
        { "param.x1",    "Point 2 In",  "Punkt 2 Ein" },
        { "param.y1",    "Point 2 Out", "Punkt 2 Aus" },
        { "param.x2",    "Point 3 In",  "Punkt 3 Ein" },
        { "param.y2",    "Point 3 Out", "Punkt 3 Aus" },
        { "param.x3",    "Point 4 In",  "Punkt 4 Ein" },
        { "param.y3",    "Point 4 Out", "Punkt 4 Aus" },
        { "param.y4",    "Point 5 Out", "Punkt 5 Aus" },

        // Auswahl
        { "choice.loop.hold",   "Hold",   "Halten" },
        { "choice.loop.repeat", "Repeat", "Wiederholen" },
        { "choice.loop.mirror", "Mirror", "Spiegeln" },

        // Anzeige
        { "label.curve", "TRANSFER CURVE", "KENNLINIE" },
        { "label.inOut", "IN → OUT",       "EIN → AUS" },
        { "tip.curve",   "Drag the points to shape the curve - double-click resets a point",
                         "Punkte ziehen formt die Kennlinie - Doppelklick setzt einen Punkt zurück" },

        // Werks-Presets (Kategorie Kreativ steht im Kit)
        { "Sättigung",       "Saturation",   "Sättigung" },
        { "Verzerrung",      "Distortion",   "Verzerrung" },
        { "Weich runden",    "Soft Round",   "Weich runden" },
        { "Röhrig schief",   "Tube Tilt",    "Röhrig schief" },
        { "Dicht",           "Dense",        "Dicht" },
        { "Übernahme",       "Crossover",    "Übernahme" },
        { "Harte Kante",     "Hard Edge",    "Harte Kante" },
        { "Gleichrichten",   "Rectify",      "Gleichrichten" },
        { "Falten",          "Fold",         "Falten" },
        { "Sägezahn-Wickel", "Saw Wrap",     "Sägezahn-Wickel" },
        { "Zick-Zack",       "Zigzag",       "Zick-Zack" },
    };
    return table;
}
