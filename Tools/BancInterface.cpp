// Banc de l'interface : chronomètre le dessin de la façade, en entier et par petites zones
// (une diode qui clignote, un bouton qu'on tourne), comme le ferait la fenêtre dans un DAW.
// Usage : GrandmereBancUI [dossier]  (le dossier, s'il est donné, reçoit des captures PNG
// à l'échelle 1 et 1,25 pour comparer le rendu d'une version à l'autre)

#include <juce_events/juce_events.h>
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"

namespace
{
template <typename T>
void trouver (juce::Component& c, std::vector<juce::Component*>& out)
{
    if (dynamic_cast<T*> (&c) != nullptr) out.push_back (&c);
    for (auto* e : c.getChildren()) trouver<T> (*e, out);
}

// Dessine une zone de l'éditeur comme le ferait la fenêtre (échelle physique s), n fois ;
// renvoie la durée moyenne d'un passage, en millisecondes
// natif : la cible est une image Direct2D, comme la fenêtre d'un plugin JUCE 8 sous Windows
bool natif = false;

juce::Image cible (int w, int h)
{
    if (natif) return juce::Image (juce::Image::ARGB, w, h, true, juce::NativeImageType());
    return juce::Image (juce::Image::ARGB, w, h, true, juce::SoftwareImageType());
}

double chrono (juce::Component& ed, juce::Rectangle<int> zone, float s, int n)
{
    auto im = cible (juce::roundToInt ((float) ed.getWidth() * s), juce::roundToInt ((float) ed.getHeight() * s));
    // un passage à blanc : les caches éventuels se remplissent comme à l'ouverture de la fenêtre
    {
        juce::Graphics g (im);
        g.addTransform (juce::AffineTransform::scale (s));
        ed.paintEntireComponent (g, true);
    }
    const auto t0 = juce::Time::getHighResolutionTicks();
    for (int i = 0; i < n; ++i)
    {
        juce::Graphics g (im);
        g.addTransform (juce::AffineTransform::scale (s));
        g.reduceClipRegion (zone);
        ed.paintEntireComponent (g, true);
    }
    const auto t1 = juce::Time::getHighResolutionTicks();
    return juce::Time::highResolutionTicksToSeconds (t1 - t0) * 1000.0 / n;
}

void capture (juce::Component& ed, float s, const juce::File& f)
{
    auto im = cible (juce::roundToInt ((float) ed.getWidth() * s), juce::roundToInt ((float) ed.getHeight() * s));
    {
        juce::Graphics g (im);
        g.addTransform (juce::AffineTransform::scale (s));
        ed.paintEntireComponent (g, true);
    }
    f.deleteFile();
    juce::FileOutputStream os (f);
    juce::PNGImageFormat().writeImageToStream (im, os);
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File dir = argc > 1 ? juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]) : juce::File();
    if (dir != juce::File()) dir.createDirectory();

    for (int mode = 0; mode < 4; ++mode)
    {
        const int avecCables = mode & 1;
        natif = mode >= 2;
        GrandmereProcessor p;
        if (avecCables)
            p.setCables ({ { gm::ModWaveOut, gm::CutoffIn }, { gm::Osc1WaveOut, gm::AttIn },
                           { gm::EnvPosOut, gm::TrigIn }, { gm::Osc2WaveOut, gm::ReverbIn } });
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        ed->setSize (1400, 842);

        {
            // ouverture : le premier dessin complet, caches vides
            auto im = cible (1400, 842);
            const auto t0 = juce::Time::getHighResolutionTicks();
            {
                juce::Graphics g (im);
                ed->paintEntireComponent (g, true);
            }
            std::printf ("%s, cible %s :\n", avecCables ? "Avec 4 cables" : "Sans cable",
                         natif ? "Direct2D (comme dans un DAW)" : "logicielle");
            std::printf ("  ouverture (premier dessin) : %.1f ms\n",
                         juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0) * 1000.0);
        }
        std::vector<juce::Component*> diodes, boutons;
        trouver<StepLed> (*ed, diodes);
        trouver<juce::Slider> (*ed, boutons);
        auto zoneDe = [&] (juce::Component* c) { return ed->getLocalArea (c, c->getLocalBounds()); };
        juce::Component* bouton = nullptr;   // le premier bouton rotatif visible
        auto visible = [&] (juce::Component* c)
        {
            for (; c != nullptr && c != ed.get(); c = c->getParentComponent())
                if (! c->isVisible()) return false;
            return true;
        };
        for (auto* b : boutons)
            if (visible (b) && static_cast<juce::Slider*> (b)->isRotary()) { bouton = b; break; }

        for (float s : { 1.0f, 1.25f })
        {
            const double entier = chrono (*ed, ed->getLocalBounds(), s, 10);
            const double diode = diodes.empty() ? 0.0 : chrono (*ed, zoneDe (diodes.front()), s, 100);
            const double tourne = bouton == nullptr ? 0.0 : chrono (*ed, zoneDe (bouton), s, 100);
            std::printf ("  echelle %.2f : facade entiere %.2f ms | diode %.3f ms | bouton %.3f ms\n",
                         s, entier, diode, tourne);
            if (dir != juce::File())
                capture (*ed, s, dir.getChildFile (juce::String ("facade-") + (natif ? "d2d-" : "logiciel-")
                                                   + (avecCables ? "cables-" : "") + juce::String (s, 2) + ".png"));
        }
        if (bouton != nullptr)
        {
            // un bouton qu'on tourne : nouvel angle à chaque image
            auto* sl = static_cast<juce::Slider*> (bouton);
            auto im = cible (1400, 842);
            const int n = 200;
            const auto t0 = juce::Time::getHighResolutionTicks();
            for (int i = 0; i < n; ++i)
            {
                sl->setValue (sl->getMinimum() + (sl->getMaximum() - sl->getMinimum()) * (double) i / n);
                juce::Graphics g (im);
                g.reduceClipRegion (zoneDe (bouton));
                ed->paintEntireComponent (g, true);
            }
            std::printf ("  bouton tourne : %.3f ms par image\n",
                         juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0) * 1000.0 / n);
        }
        std::printf ("  (diode du pas a 40 Hz : %.0f %% du fil de l'interface a l'echelle 1)\n",
                     diodes.empty() ? 0.0 : chrono (*ed, zoneDe (diodes.back()), 1.0f, 100) * 4.0);
    }
    return 0;
}
