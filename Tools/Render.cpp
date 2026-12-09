// Rend des scénarios de jeu hors DAW et écrit des WAV, pour écouter et mesurer sans DAW.
// Usage : GrandmereRender <dossier de sortie>

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>
#include "../Source/PluginProcessor.h"

namespace
{
// Par défaut : 48 kHz, blocs de 512, WAV 24 bits. Un banc de mesure
// les change par l'environnement : BANC_FE (Hz), BANC_BLOC (échantillons), BANC_FLOTTANT=1 (WAV
// flottant 32 bits). Sans ces variables, rien ne change.
double rate = 48000.0;
int block = 512;
int bitsWav = 24;

// Position d'un événement dans le bloc [start, start + n), ou -1. Par défaut : le calcul d'origine.
// Au banc : l'instant est arrondi sur la grille des échantillons, la même quelle que soit la taille de bloc.
bool bancExact = false;

int positionDans (double t, int start, int n)
{
    if (bancExact)
    {
        const auto p = (juce::int64) std::llround (t * rate);
        return p >= start && p < start + n ? (int) (p - start) : -1;
    }
    const double t0 = start / rate, t1 = (start + n) / rate;
    return t >= t0 && t < t1 ? (int) ((t - t0) * rate) : -1;
}

// Un changement de réglage part au début d'un bloc. Par défaut : le bloc qui contient l'instant.
// Au banc : le bloc qui commence sur la grille d'origine (512 échantillons à 48 kHz), pour que le
// changement tombe au même instant quelle que soit la taille de bloc.
bool changementIci (double t, int start, int n)
{
    if (bancExact)
    {
        const auto grille = (juce::int64) std::llround (512.0 * rate / 48000.0);
        const auto p = (juce::int64) std::floor (t * rate / (double) grille) * grille;
        return p >= start && p < start + n;
    }
    return t >= start / rate && t < (start + n) / rate;
}

void lireBanc()
{
    auto env = [] (const char* nom) { return juce::SystemStats::getEnvironmentVariable (nom, {}); };
    if (env ("BANC_FE").isNotEmpty()) rate = env ("BANC_FE").getDoubleValue();
    if (env ("BANC_BLOC").isNotEmpty()) block = env ("BANC_BLOC").getIntValue();
    if (env ("BANC_FLOTTANT") == "1") bitsWav = 32;
    bancExact = env ("BANC_FE").isNotEmpty() || env ("BANC_BLOC").isNotEmpty();
}

struct Note { double on, off; int note; float vel; };
struct Change { double at; const char* id; float value; };

void set (GrandmereProcessor& p, const char* id, float value)
{
    auto* param = p.apvts.getParameter (id);
    param->setValueNotifyingHost (param->convertTo0to1 (value));
}

bool render (const juce::File& dir, const juce::String& name, double seconds,
             std::vector<std::pair<const char*, float>> params,
             std::vector<Note> notes, std::vector<Change> changes = {}, std::vector<Cable> cables = {}, int programme = -1)
{
    GrandmereProcessor p;
    // essais A/B sans toucher aux réglages par défaut : GM_VCA=0|1|2, GM_RESSORT_INVERSE=0|1
    {
        auto env = [] (const char* nom) { return juce::SystemStats::getEnvironmentVariable (nom, {}); };
        if (env ("GM_VCA").isNotEmpty()) p.vcaLoi = env ("GM_VCA").getIntValue();
        if (env ("GM_RESSORT_INVERSE").isNotEmpty()) p.ressortInverse = env ("GM_RESSORT_INVERSE") == "1";
    }
    for (auto& [id, v] : params) set (p, id, v);
    if (programme >= 0) p.setCurrentProgram (programme);
    else p.setCables (cables);
    p.setRateAndBufferSizeDetails (rate, block);
    p.prepareToPlay (rate, block);

    const int total = (int) (seconds * rate);
    juce::AudioBuffer<float> out (2, total);
    juce::AudioBuffer<float> buf (2, block);

    for (int start = 0; start < total; start += block)
    {
        const int n = std::min (block, total - start);
        for (auto& c : changes)
            if (changementIci (c.at, start, n))
            {
                if (c.id[0] == '!') p.pressButton ((int) c.value); // « ! » : bouton PLAY/HOLD/TAP
                else set (p, c.id, c.value);
            }

        juce::MidiBuffer midi;
        for (auto& nt : notes)
        {
            if (const int at = positionDans (nt.on, start, n); at >= 0)
                midi.addEvent (juce::MidiMessage::noteOn (1, nt.note, nt.vel), at);
            if (const int at = positionDans (nt.off, start, n); at >= 0)
                midi.addEvent (juce::MidiMessage::noteOff (1, nt.note), at);
        }
        buf.setSize (2, n, false, false, true);
        buf.clear();
        p.processBlock (buf, midi);
        for (int ch = 0; ch < 2; ++ch)
            out.copyFrom (ch, start, buf, ch, 0, n);
    }

    int bad = 0;
    double sum = 0.0;
    float peak = 0.0f;
    for (int i = 0; i < total; ++i)
    {
        const float s = out.getSample (0, i);
        if (! std::isfinite (s)) { ++bad; continue; }
        peak = std::max (peak, std::abs (s));
        sum += (double) s * s;
    }
    const double rms = std::sqrt (sum / total);
    std::printf ("%-12s pic %6.1f dBFS  RMS %6.1f dBFS  NaN/inf %d\n", name.toRawUTF8(),
                 juce::Decibels::gainToDecibels (peak, -120.0f),
                 juce::Decibels::gainToDecibels ((float) rms, -120.0f), bad);

    auto file = dir.getChildFile (name + ".wav");
    file.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (file), rate, 2, bitsWav, {}, 0));
    if (w == nullptr) return false;
    w->writeFromAudioSampleBuffer (out, 0, total);
    return bad == 0 && peak < 1.0f;
}
// Contrôle de l'échelle face au 904A simulé (docs/spice/sim904a.py) : mêmes quatre essais, mêmes
// réglages, à la fréquence interne du plugin, sans fondu comme le plugin. Correspondance des niveaux :
// 0,5 (mixeur à mi-course) = 1 V sur le 904A. Depuis le 2026-11-12, l'échelle est tirée du circuit et
// n'a plus de réglage à caler ; la comparaison complète au SPICE, à fondu égal, est dans
// le papier de recherche.
// Usage : GrandmereRender --calage [3904] [machine]
//   3904 : la carte du 2N3904 au lieu du 2N3392 ; machine : les deux écarts « machine »
//   (résonance tenue, accord juste), écartés à l'écoute
void ladderCalibration (bool carte3904, bool machine)
{
    constexpr double fsi = 192000.0;
    const double twoPi = juce::MathConstants<double>::twoPi;
    auto make = [&]
    {
        gm::Ladder l;
        l.q = carte3904 ? gm::q2N3904 : gm::q2N3392;
        l.resonanceTenue = l.accordJuste = machine;
        l.prepare ((float) fsi);
        return l;
    };
    auto run = [&] (float fc, float k, double seconds, std::function<float (int)> in)
    {
        auto l = make();
        const float g = std::tan (juce::MathConstants<float>::pi * fc / (float) fsi);
        std::vector<float> out ((size_t) (seconds * fsi));
        for (size_t i = 0; i < out.size(); ++i) out[i] = l.process (in ((int) i), g, k);
        return out;
    };
    // amplitude d'une composante par corrélation fenêtrée (Hann) sur la fin du signal
    auto amp = [&] (const std::vector<float>& y, size_t from, double f)
    {
        const size_t n = y.size() - from;
        double re = 0.0, im = 0.0;
        for (size_t i = 0; i < n; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos (twoPi * (double) i / (double) n);
            re += w * y[from + i] * std::cos (twoPi * f * (double) i / fsi);
            im += w * y[from + i] * std::sin (twoPi * f * (double) i / fsi);
        }
        return std::sqrt (re * re + im * im);
    };
    auto rms = [] (const std::vector<float>& y, size_t from)
    {
        double s = 0.0;
        for (size_t i = from; i < y.size(); ++i) s += (double) y[i] * y[i];
        return std::sqrt (s / (double) (y.size() - from));
    };
    auto db = [] (double v) { return 20.0 * std::log10 (std::max (v, 1e-12)); };
    auto sine = [&] (double a, double f) { return [=] (int i) { return (float) (a * std::sin (twoPi * f * i / fsi)); }; };

    std::printf ("Échelle : carte %s, %s\n", carte3904 ? "2N3904" : "2N3392",
                 machine ? "résonance tenue et accord juste" : "le 904A seul (réglage installé)");

    std::printf ("\n1. Perte de grave (40 Hz, coupure 1 kHz)      SPICE sans fondu : -13,6 dB à k = 3,78\n");
    double ref = 0.0;
    for (float k : { 0.0f, 1.0f, 2.0f, 3.0f, 3.5f, 3.78f })
    {
        auto y = run (1000.0f, k, 1.0, sine (0.01, 40.0));
        const double v = rms (y, y.size() / 2);
        if (k == 0.0f) ref = v;
        std::printf ("   k = %.2f : %6.1f dB\n", k, db (v / ref));
    }

    std::printf ("\n2. Saturation, 100 Hz, k = 0, coupure 10 kHz  SPICE H3 : -57 / -32 / -17 / -12\n");
    for (double a : { 0.125, 0.5, 1.0, 2.0 })
    {
        auto y = run (10000.0f, 0.0f, 0.5, sine (a, 100.0));
        const size_t from = y.size() / 5;
        const double h1 = amp (y, from, 100.0);
        std::printf ("   %.3f : H2 %6.1f  H3 %6.1f  H5 %6.1f\n", a, db (amp (y, from, 200.0) / h1),
                     db (amp (y, from, 300.0) / h1), db (amp (y, from, 500.0) / h1));
    }

    std::printf ("\n3. Pic de résonance selon le niveau, k = 2,3  SPICE à fondu égal (2N3392) : 847 / 653 / 378 Hz\n");
    for (double a : { 0.025, 0.5, 1.5 })
    {
        // le SPICE passe l'entrée par le fondu du 904A : même attaque ici, × (1 − k / 4,97)
        const double fondu = 1.0 - 2.3 / (0.071 * 70.0);
        double best = 0.0, bestF = 0.0;
        for (double f = 250.0; f <= 1400.0; f += 25.0)
        {
            auto y = run (1000.0f, 2.3f, 0.08, sine (a * fondu, f));
            const double gain = rms (y, y.size() / 2) / (a / std::sqrt (2.0));
            if (gain > best) { best = gain; bestF = f; }
        }
        std::printf ("   %.3f : pic à %4.0f Hz, %5.1f dB\n", a, bestF, db (best));
    }

    std::printf ("\n4. Auto-oscillation, k = 4,5                  SPICE à 1 kHz : H2 -46, H3 -54\n");
    for (float fc : { 40.0f, 200.0f, 1000.0f, 5000.0f })
    {
        const double dur = fc < 100.0f ? 10.0 : 1.0; // dans le grave, l'oscillation met longtemps à s'installer
        auto y = run (fc, 4.5f, dur, [] (int i) { return i < 20 ? 0.1f : 0.0f; });
        const size_t from = y.size() / 2;
        // fréquence par passages à zéro montants, interpolés
        double first = -1.0, last = 0.0; int count = 0;
        for (size_t i = from + 1; i < y.size(); ++i)
            if (y[i - 1] < 0.0f && y[i] >= 0.0f)
            {
                const double t = (double) (i - 1) + y[i - 1] / (y[i - 1] - y[i]);
                if (first < 0.0) first = t;
                last = t; ++count;
            }
        const double f0 = count > 1 ? (count - 1) * fsi / (last - first) : 0.0;
        const double h1 = amp (y, from, f0);
        std::printf ("   %5.0f Hz : mesuré %7.1f Hz, efficace %6.1f dB, H2 %6.1f  H3 %6.1f  H5 %6.1f\n", fc, f0,
                     db (rms (y, from)), db (amp (y, from, 2 * f0) / h1), db (amp (y, from, 3 * f0) / h1),
                     db (amp (y, from, 5 * f0) / h1));
    }
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    lireBanc();
    if (argc > 1 && juce::String (argv[1]) == "--calage")
    {
        bool carte3904 = false, machine = false;
        for (int a = 2; a < argc; ++a)
        {
            carte3904 = carte3904 || juce::String (argv[a]) == "3904";
            machine = machine || juce::String (argv[a]) == "machine";
        }
        ladderCalibration (carte3904, machine);
        return 0;
    }
    // Usage : GrandmereRender --prereglages <dossier> : une phrase par préréglage d'usine
    if (argc > 1 && juce::String (argv[1]).startsWith ("--") && argc < 3 && juce::String (argv[1]) != "--calage")
    {
        std::printf ("%s : il manque le dossier de sortie\n", argv[1]);
        return 1;
    }
    // Usage : GrandmereRender --episode1 <dossier> : les sons de l'épisode 1 de la série verticale
    // (« Le chemin du son », marque/communication/scenario-grandmere-chemin-du-son.md). Un Do (MIDI 60),
    // patch par défaut ; pour écouter une étape, sa sortie est câblée sur l'entrée du VCA en mode DRONE,
    // ressort à 0, comme on le ferait sur la machine.
    if (argc > 2 && juce::String (argv[1]) == "--episode1")
    {
        const juce::File d { juce::String (argv[2]) };
        d.createDirectory();
        using namespace gm;
        const float drone = 2.0f;
        bool oke = true;
        // Les instants des changements (niveaux à fond, résonance à fond) tombent sur les mots de la voix off :
        // voir PLANS dans marque/motion-episode1/episode1.html et outils/preparer.py.
        // 1 · l'oscillateur 1 seul, tenu
        oke &= render (d, "e1-1-oscillateur", 10.5, { { "vcaMode", drone }, { "reverb", 0.0f } },
                       { { 0.0, 10.4, 60, 0.9f } }, {}, { { Osc1WaveOut, VcaIn } });
        // 2 · la sortie du mixeur ; à 5,4 s (« si je pousse les niveaux »), les deux niveaux à fond 1,6 s
        oke &= render (d, "e1-2-mixeur", 10.5, { { "vcaMode", drone }, { "reverb", 0.0f } },
                       { { 0.0, 10.4, 60, 0.9f } },
                       { { 5.4, "mix1", 10.0f }, { 5.4, "mix2", 10.0f }, { 7.0, "mix1", 5.0f }, { 7.0, "mix2", 5.0f } },
                       { { MixOut, VcaIn } });
        // 3 · la sortie du filtre : l'enveloppe l'ouvre à chaque note ; à 7,6 s (« résonance à fond »), résonance à 10
        oke &= render (d, "e1-3-filtre", 12.5, { { "vcaMode", drone }, { "reverb", 0.0f } },
                       { { 0.3, 1.8, 60, 0.9f }, { 2.5, 4.0, 60, 0.9f }, { 4.7, 6.2, 60, 0.9f }, { 6.9, 12.4, 60, 0.9f } },
                       { { 7.6, "res", 10.0f } }, { { FiltOut, VcaIn } });
        // 4 · le patch par défaut sans ressort : l'enveloppe commande le VCA
        oke &= render (d, "e1-4-vca", 12.5, { { "reverb", 0.0f } },
                       { { 0.3, 1.9, 60, 0.9f }, { 2.9, 4.5, 60, 0.9f }, { 5.5, 7.1, 60, 0.9f }, { 8.1, 9.7, 60, 0.9f } });
        // 4 bis · deux formes d'enveloppe (« une note qui tombe comme un piano, ou qui monte doucement comme un violon »)
        oke &= render (d, "e1-4-piano", 3.0, { { "reverb", 0.0f }, { "attack", 0.005f }, { "decay", 1.0f },
                                               { "sustain", 0.0f }, { "release", 0.8f } },
                       { { 0.2, 1.6, 60, 0.9f } });
        oke &= render (d, "e1-4-violon", 3.0, { { "reverb", 0.0f }, { "attack", 0.9f }, { "decay", 0.5f },
                                                { "sustain", 8.0f }, { "release", 0.5f } },
                       { { 0.2, 2.0, 60, 0.9f } });
        // 5 · le patch par défaut complet, avec le ressort
        oke &= render (d, "e1-5-complet", 6.0, {}, { { 0.2, 1.7, 60, 0.9f } });

        // La façade dans chaque état du patch, pour que l'image montre ce que dit la voix
        auto capture = [&d] (GrandmereProcessor& q, const char* nom)
        {
            std::unique_ptr<juce::AudioProcessorEditor> ed (q.createEditor());
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            juce::FileOutputStream os (d.getChildFile (nom));
            os.setPosition (0); os.truncate();
            juce::PNGImageFormat().writeImageToStream (img, os);
        };
        struct Etat { const char* nom; std::vector<std::pair<const char*, float>> params; std::vector<Cable> cables; bool touche; };
        const std::vector<Etat> etats {
            { "facade-defaut.png",    {}, {}, false },
            { "facade-defaut-do.png", {}, {}, true },
            { "facade-osc.png",       { { "vcaMode", drone }, { "reverb", 0.0f } }, { { Osc1WaveOut, VcaIn } }, true },
            { "facade-mix.png",       { { "vcaMode", drone }, { "reverb", 0.0f } }, { { MixOut, VcaIn } }, true },
            { "facade-mix-fond.png",  { { "vcaMode", drone }, { "reverb", 0.0f }, { "mix1", 10.0f }, { "mix2", 10.0f } }, { { MixOut, VcaIn } }, true },
            { "facade-filt.png",      { { "vcaMode", drone }, { "reverb", 0.0f } }, { { FiltOut, VcaIn } }, false },
            { "facade-filt-res.png",  { { "vcaMode", drone }, { "reverb", 0.0f }, { "res", 10.0f } }, { { FiltOut, VcaIn } }, true },
            { "facade-vca.png",       { { "reverb", 0.0f } }, {}, false },
            { "facade-piano.png",     { { "reverb", 0.0f }, { "attack", 0.005f }, { "decay", 1.0f }, { "sustain", 0.0f }, { "release", 0.8f } }, {}, true },
            { "facade-violon.png",    { { "reverb", 0.0f }, { "attack", 0.9f }, { "decay", 0.5f }, { "sustain", 8.0f }, { "release", 0.5f } }, {}, true },
        };
        for (auto& e : etats)
        {
            GrandmereProcessor q;
            for (auto& [id, v] : e.params) set (q, id, v);
            q.setCables (e.cables);
            if (e.touche) q.keyboardState.noteOn (1, 60, 0.8f);
            capture (q, e.nom);
        }
        return oke ? 0 : 1;
    }
    if (argc > 2 && juce::String (argv[1]) == "--prereglages")
    {
        const juce::File d { juce::String (argv[2]) };
        d.createDirectory();
        std::vector<Note> phrase;
        const int ns[] = { 36, 43, 48, 51, 55, 48, 43, 60 };
        for (int k = 0; k < 8; ++k) phrase.push_back ({ k * 0.4, k * 0.4 + 0.3, ns[k], 0.9f });
        phrase.push_back ({ 3.4, 5.0, 48, 0.9f });
        bool okp = true;
        GrandmereProcessor q;
        for (int i = 0; i < q.getNumPrograms(); ++i)
            okp &= render (d, juce::String (i).paddedLeft ('0', 2) + "-" + q.getProgramName (i).retainCharacters ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 ").replaceCharacter (' ', '-'),
                           6.5, {}, phrase, {}, {}, i);
        {
            // aller-retour d'un patch de l'utilisateur : la Basse synchro (boutons + câbles), écrite dans le
            // dossier de rendu, rechargée dans un autre processeur
            GrandmereProcessor a, b;
            a.setCurrentProgram (2);
            const auto f = d.getChildFile (juce::String ("essai") + GrandmereProcessor::extensionPrereglage);
            const bool ecrit = a.enregistrerPrereglage (f), lu = b.chargerPrereglage (f);
            int ecarts = 0;
            for (int k = 0; k < a.getParameters().size(); ++k)
                if (a.getParameters()[k]->getValue() != b.getParameters()[k]->getValue()) ++ecarts;
            const bool cablesOk = a.getCables() == b.getCables() && a.getCables().size() == 2;
            std::printf ("aller-retour : ecrit %d, lu %d, parametres differents %d, cables %s\n", (int) ecrit, (int) lu, ecarts,
                         cablesOk ? "identiques" : "DIFFERENTS");
            okp &= ecrit && lu && ecarts == 0 && cablesOk;
        }
        {
            // Entrées hostiles (préréglage partagé, projet abîmé, boucle de patch) : rien ne doit planter,
            // et la voix doit rester saine (pas de NaN ni d'infini en sortie)
            auto joueSain = [] (GrandmereProcessor& c)
            {
                c.prepareToPlay (48000.0, 512);
                juce::AudioBuffer<float> buf (2, 512);
                bool sain = true;
                for (int blk = 0; blk < 200; ++blk)
                {
                    juce::MidiBuffer m;
                    if (blk == 0) m.addEvent (juce::MidiMessage::noteOn (1, 48, 0.9f), 0);
                    if (blk == 150) m.addEvent (juce::MidiMessage::noteOff (1, 48), 600); // au-delà du bloc
                    c.processBlock (buf, m);
                    for (int ch = 0; ch < 2; ++ch)
                        for (int k = 0; k < 512; ++k) sain = sain && std::isfinite (buf.getSample (ch, k));
                }
                juce::AudioBuffer<float> vide (2, 0);
                juce::MidiBuffer m0;
                c.processBlock (vide, m0); // bloc vide : l'hôte en envoie
                for (auto* prm : c.getParameters()) sain = sain && std::isfinite (prm->getValue());
                return sain;
            };
            juce::String imbrique;
            for (int k = 0; k < 20000; ++k) imbrique << "<a>";
            struct Cas { const char* nom; juce::String texte; bool lisible; };
            const Cas cas[] = {
                { "valeurs-folles", "<PREREGLAGE_GRANDMERE><PARAM id=\"cutoff\" valeur=\"nan\"/><PARAM id=\"volume\" valeur=\"-1e30\"/>"
                                    "<PARAM id=\"attack\" valeur=\"-5\"/><PARAM id=\"res\" valeur=\"inf\"/><PARAM id=\"osc1Oct\" valeur=\"nan\"/>"
                                    "<CABLES>24-17,24-18,30-19,20-23,24-25,999-3,-4-5,abc,3-3,24-17</CABLES></PREREGLAGE_GRANDMERE>", true },
                { "mauvaise-racine", "<AUTRE/>", false },
                { "casse", "<PREREGLAGE_GRANDMERE><PARAM", false },
                { "imbrique", "<PREREGLAGE_GRANDMERE>" + imbrique, false },
            };
            for (auto& k : cas)
            {
                const auto f = d.getChildFile (juce::String ("hostile-") + k.nom + GrandmereProcessor::extensionPrereglage);
                f.replaceWithText (k.texte);
                GrandmereProcessor c;
                const bool lu = c.chargerPrereglage (f);
                const bool sain = joueSain (c);
                std::printf ("hostile %s : lu %d (attendu %d), voix %s\n", k.nom, (int) lu, (int) k.lisible, sain ? "saine" : "EMPOISONNEE");
                okp &= lu == k.lisible && sain;
                f.deleteFile();
            }
            {
                // boucle de patch qui s'emballe : ATT → deux multiples → ATT IN, ATT à fond
                GrandmereProcessor c;
                c.setCables ({ { gm::AttOut, gm::Mult1 }, { gm::AttOut, gm::Mult2 }, { gm::EnvPosOut, gm::Mult3 },
                               { gm::Mult4, gm::AttIn }, { gm::AttOut, gm::FiltIn }, { gm::AttOut, gm::Osc2PitchIn } });
                if (auto* prm = c.apvts.getParameter ("att")) prm->setValueNotifyingHost (1.0f);
                const bool sain = joueSain (c);
                std::printf ("boucle de patch : voix %s\n", sain ? "saine" : "EMPOISONNEE");
                okp &= sain;
            }
            {
                // projet abîmé : un NaN dans l'état sauvegardé
                GrandmereProcessor a, c;
                juce::MemoryBlock mb;
                a.getStateInformation (mb);
                auto xml = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize());
                for (auto* e : xml->getChildWithTagNameIterator ("PARAM"))
                    if (e->getStringAttribute ("id") == "cutoff" || e->getStringAttribute ("id") == "volume")
                        e->setAttribute ("value", "nan");
                juce::MemoryBlock abime;
                juce::AudioProcessor::copyXmlToBinary (*xml, abime);
                c.setStateInformation (abime.getData(), (int) abime.getSize());
                const bool sain = joueSain (c);
                std::printf ("projet abime : voix %s\n", sain ? "saine" : "EMPOISONNEE");
                okp &= sain;
            }
        }
        std::printf (okp ? "OK\n" : "PROBLEME\n");
        return okp ? 0 : 1;
    }
    // Usage : GrandmereRender --oscillateurs <dossier> : chaque forme de l'osc 1 seule, filtre ouvert,
    // une phrase sur quatre octaves, puis le patch « deux scies »
    if (argc > 2 && juce::String (argv[1]) == "--oscillateurs")
    {
        const juce::File d { juce::String (argv[2]) };
        d.createDirectory();
        std::vector<Note> phrase;
        const int ns[] = { 36, 43, 48, 55, 60, 67, 72, 79, 84 };
        for (int i = 0; i < 9; ++i) phrase.push_back ({ i * 0.5, i * 0.5 + 0.42, ns[i], 0.9f });
        const char* noms[] = { "1-triangle", "2-scie", "3-carre", "4-impulsion" };
        bool oko = true;
        for (int w = 0; w < 4; ++w)
            oko &= render (d, noms[w], 5.0, { { "osc1Wave", (float) w }, { "mix1", 6.0f }, { "mix2", 0.0f }, { "cutoff", 12000.0f },
                                              { "res", 0.0f }, { "envAmt", 0.0f }, { "sustain", 10.0f }, { "reverb", 0.0f } }, phrase);
        std::vector<Note> basse;
        const int sb[] = { 38, 38, 50, 38, 41, 38, 45, 43 };
        for (int i = 0; i < 16; ++i) basse.push_back ({ i * 0.25, i * 0.25 + 0.18, sb[i % 8], 0.9f });
        oko &= render (d, "5-basse-deux-scies", 4.5, { { "mix1", 8.0f }, { "mix2", 8.0f }, { "cutoff", 500.0f }, { "res", 3.0f },
                                                       { "envAmt", 5.0f }, { "decay", 0.25f }, { "sustain", 2.0f }, { "reverb", 0.0f } }, basse);
        return oko ? 0 : 1;
    }

    const juce::File dir (argc > 1 ? juce::String (argv[1]) : juce::File::getCurrentWorkingDirectory().getFullPathName());
    dir.createDirectory();

    std::vector<Note> bassline;
    const int seq[] = { 38, 38, 50, 38, 41, 38, 45, 43 };
    for (int i = 0; i < 16; ++i)
        bassline.push_back ({ i * 0.25, i * 0.25 + 0.18, seq[i % 8], 0.9f });

    bool ok = true;
    ok &= render (dir, "01-basse", 4.5, { { "cutoff", 400.0f }, { "res", 4.0f }, { "envAmt", 5.0f }, { "decay", 0.25f },
                                          { "sustain", 2.0f }, { "reverb", 0.0f } }, bassline);
    ok &= render (dir, "02-resonance", 5.0, { { "mix1", 0.0f }, { "mix2", 0.0f }, { "res", 10.0f }, { "kbdTrack", 2.0f },
                                              { "cutoff", 300.0f }, { "envAmt", 0.0f }, { "sustain", 10.0f }, { "reverb", 0.0f } },
                  { { 0.0, 1.0, 48, 1.0f }, { 1.2, 2.2, 60, 1.0f }, { 2.4, 3.4, 72, 1.0f } });
    ok &= render (dir, "03-synchro", 4.0, { { "sync", 1.0f }, { "mix1", 0.0f }, { "mix2", 6.0f }, { "cutoff", 6000.0f },
                                            { "envAmt", 0.0f }, { "sustain", 10.0f }, { "reverb", 0.0f } },
                  { { 0.0, 3.5, 45, 1.0f } },
                  { { 0.5, "osc2Freq", 2.5f }, { 1.0, "osc2Freq", 5.0f }, { 1.5, "osc2Freq", 7.5f }, { 2.0, "osc2Freq", 10.0f } });
    ok &= render (dir, "04-ressort", 5.0, { { "reverb", 6.0f }, { "cutoff", 3000.0f }, { "decay", 0.15f }, { "sustain", 0.0f },
                                            { "release", 0.1f } },
                  { { 0.0, 0.1, 57, 1.0f }, { 2.0, 2.1, 64, 1.0f } });
    ok &= render (dir, "05-glissando", 4.0, { { "glide", 6.0f }, { "cutoff", 2000.0f }, { "sustain", 8.0f }, { "reverb", 2.0f } },
                  { { 0.0, 1.5, 48, 1.0f }, { 1.0, 3.0, 60, 1.0f }, { 2.5, 3.5, 55, 1.0f } });
    ok &= render (dir, "06-saturation", 3.0, { { "mix1", 10.0f }, { "mix2", 10.0f }, { "mixN", 3.0f }, { "cutoff", 1500.0f },
                                               { "res", 6.0f }, { "volume", 10.0f }, { "reverb", 0.0f } },
                  { { 0.0, 2.5, 36, 1.0f } });
    ok &= render (dir, "07-lfo-eb", 4.0, { { "lfoRate", 8.0f }, { "cutoff", 600.0f }, { "res", 6.0f },
                                           { "sustain", 10.0f }, { "pwAmt", 8.0f }, { "modWheel", 6.0f }, { "osc1Wave", 2.0f },
                                           { "pitchAmt", 0.0f } },
                  { { 0.0, 3.5, 43, 1.0f } }, {}, { { gm::ShOut, gm::CutoffIn } });

    // Câbles : modulation d'amplitude en mode DRONE, LFO en audio vers l'entrée du VCA
    ok &= render (dir, "08-am-drone", 3.0, { { "vcaMode", 2.0f }, { "lfoRate", 6.0f }, { "lfoWave", 3.0f }, { "reverb", 0.0f } },
                  { { 0.0, 2.5, 48, 1.0f } }, {}, { { gm::ModWaveOut, gm::VcaAmtIn } });
    // Osc 2 filtré seul par le passe-haut puis renvoyé dans le mixeur (astuce du manuel)
    ok &= render (dir, "09-osc2-ph", 3.0, { { "hpfFreq", 3000.0f }, { "mix1", 0.0f }, { "mix2", 6.0f }, { "cutoff", 12000.0f },
                                            { "envAmt", 0.0f }, { "sustain", 10.0f }, { "reverb", 0.0f } },
                  { { 0.0, 2.5, 45, 1.0f } }, {}, { { gm::Osc2WaveOut, gm::HpfIn }, { gm::HpfOut, gm::MixOsc2In } });
    ok &= render (dir, "09-osc2-sans", 3.0, { { "hpfFreq", 3000.0f }, { "mix1", 0.0f }, { "mix2", 6.0f }, { "cutoff", 12000.0f },
                                              { "envAmt", 0.0f }, { "sustain", 10.0f }, { "reverb", 0.0f } },
                  { { 0.0, 2.5, 45, 1.0f } });
    // Multiple : l'E/B part à la fois vers la coupure et la hauteur de l'osc 1
    ok &= render (dir, "10-mult", 4.0, { { "lfoRate", 6.0f }, { "cutoff", 900.0f }, { "res", 5.0f }, { "sustain", 10.0f },
                                         { "mix2", 0.0f }, { "att", 3.0f } },
                  { { 0.0, 3.5, 50, 1.0f } }, {},
                  { { gm::ShOut, gm::Mult1 }, { gm::Mult2, gm::CutoffIn }, { gm::Mult3, gm::AttIn }, { gm::AttOut, gm::Osc1PitchIn } });

    // Arpégiateur : do-mi-sol tenus, 2 octaves, aller-retour, vitesse libre 9,33 pas/s (croches à 280 BPM)
    ok &= render (dir, "11-arp", 3.0, { { "arpPlay", 1.0f }, { "arpOct", 1.0f }, { "arpDir", 1.0f }, { "arpSync", 0.0f }, { "arpHz", 28.0f / 3.0f },
                                        { "cutoff", 3000.0f }, { "reverb", 0.0f } },
                  { { 0.0, 2.8, 48, 1.0f }, { 0.01, 2.8, 52, 1.0f }, { 0.02, 2.8, 55, 1.0f } });
    // Séquenceur : enregistre do, mib, sol, silence, sib ; puis lecture transposée
    ok &= render (dir, "12-seq", 5.0, { { "arpMode", 2.0f }, { "arpSync", 0.0f }, { "arpHz", 28.0f / 3.0f }, { "cutoff", 3000.0f }, { "reverb", 0.0f } },
                  { { 0.0, 0.1, 48, 1.0f }, { 0.2, 0.3, 51, 1.0f }, { 0.4, 0.5, 55, 1.0f }, { 0.8, 0.9, 58, 1.0f },
                    { 1.2, 3.0, 48, 1.0f }, { 3.0, 4.8, 53, 1.0f } },
                  { { 0.6, "!", 1.0f }, { 1.0, "arpMode", 1.0f }, { 1.05, "arpPlay", 1.0f } });
    // Vitesse libre balayée de 2 à 30 pas/s : l'arpège qui accélère
    {
        std::vector<Change> accel;
        for (int i = 0; i <= 30; ++i) accel.push_back ({ 0.1 * i, "arpHz", 2.0f * std::pow (15.0f, (float) i / 30.0f) });
        ok &= render (dir, "13-arp-accel", 3.5, { { "arpPlay", 1.0f }, { "arpOct", 2.0f }, { "arpSync", 0.0f }, { "arpHz", 2.0f },
                                                  { "decay", 0.1f }, { "sustain", 3.0f }, { "cutoff", 3000.0f }, { "reverb", 0.0f } },
                      { { 0.0, 3.4, 48, 1.0f }, { 0.01, 3.4, 52, 1.0f }, { 0.02, 3.4, 55, 1.0f } }, accel);
    }

    // Notes collées en jeu direct (la fin de l'une et le début de la suivante sur le même échantillon) :
    // chacune doit relancer l'enveloppe (attaque visible à 1 s et 2 s)
    ok &= render (dir, "14-notes-collees", 3.5, { { "attack", 0.002f }, { "decay", 0.25f }, { "sustain", 2.0f },
                                                  { "release", 0.1f }, { "envAmt", 6.0f }, { "cutoff", 300.0f },
                                                  { "reverb", 0.0f } },
                  { { 0.0, 1.0, 45, 1.0f }, { 1.0, 2.0, 41, 1.0f }, { 2.0, 3.0, 43, 1.0f } });
    // Le patch par défaut, tous réglages d'usine : sert à suivre le niveau d'une version à l'autre
    {
        // un patch joué dans un DAW le 2026-11-30 : arpège 1/16 à 120, C3 F3 A3,
        // deux scies à l'unisson à fond dans le mélangeur, coupure 20 Hz ouverte par l'enveloppe
        std::vector<Note> arpLive;
        const int an[] = { 48, 53, 57 };
        for (int k = 0; k < 32; ++k) arpLive.push_back ({ k * 0.125, k * 0.125 + 0.12375, an[k % 3], 0.8f });
        ok &= render (dir, "16-arp-live", 4.5, { { "osc1Oct", 2.0f }, { "osc2Oct", 1.0f }, { "mix1", 10.0f }, { "mix2", 10.0f },
                      { "cutoff", 20.1f }, { "res", 0.0f }, { "envAmt", 10.0f }, { "kbdTrack", 1.0f }, { "attack", 0.021f },
                      { "decay", 0.509f }, { "sustain", 8.0f }, { "release", 0.307f }, { "reverb", 3.0f }, { "volume", 6.0f },
                      { "lfoRate", 0.07f } }, arpLive);
    }
    ok &= render (dir, "15-patch-defaut", 6.0, {},
                  { { 0.0, 0.45, 45, 1.0f }, { 0.5, 0.95, 48, 1.0f }, { 1.0, 1.45, 52, 1.0f }, { 1.5, 2.9, 57, 1.0f },
                    { 3.0, 3.45, 45, 1.0f }, { 3.5, 3.95, 43, 1.0f }, { 4.0, 5.4, 40, 1.0f } });

    {
        // Captures de l'interface, pour vérifier la mise en page sans ouvrir de DAW : à la taille
        // d'origine, en petite fenêtre, et en jeu (touches enfoncées, PLAY allumé, synchro engagée)
        auto capture = [&dir] (juce::AudioProcessorEditor& ed, const char* nom)
        {
            auto img = ed.createComponentSnapshot (ed.getLocalBounds(), true, 1.0f);
            juce::FileOutputStream os (dir.getChildFile (nom));
            os.setPosition (0); os.truncate();
            juce::PNGImageFormat().writeImageToStream (img, os);
        };
        GrandmereProcessor p;
        p.setCables ({ { gm::Osc2WaveOut, gm::HpfIn }, { gm::HpfOut, gm::MixOsc2In }, { gm::ShOut, gm::CutoffIn },
                       { gm::EnvPosOut, gm::Osc2PitchIn } });
        {
            std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
            capture (*ed, "interface.png");
            ed->setSize (ed->getWidth() * 3 / 4, ed->getHeight() * 3 / 4);
            capture (*ed, "interface_petite.png");
        }
        p.apvts.state.removeProperty ("largeurFenetre", nullptr);   // la petite fenêtre a été mémorisée
        set (p, "arpPlay", 1.0f);
        set (p, "sync", 1.0f);
        set (p, "legatoGlide", 1.0f);
        set (p, "arpSync", 0.0f);
        for (int n : { 48, 52, 55, 58 }) p.keyboardState.noteOn (1, n, 0.8f);
        {
            std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
            capture (*ed, "interface_jeu.png");
        }
    }

    std::printf (ok ? "OK\n" : "ECHEC\n");
    return ok ? 0 : 1;
}
