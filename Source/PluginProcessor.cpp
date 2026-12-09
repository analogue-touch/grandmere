#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
using Attr = juce::AudioParameterFloatAttributes;

juce::NormalisableRange<float> logRange (float lo, float hi)
{
    return { lo, hi,
             [] (float s, float e, float t) { return s * std::pow (e / s, t); },
             [] (float s, float e, float v) { return std::log (std::clamp (v, s, e) / s) / std::log (e / s); },
             {} };
}

// Course d'un potentiomètre logarithmique (« audio ») dans un circuit RC : le temps suit la
// résistance, (b^t − 1)/(b − 1). Plus b est grand, plus le début de course est étiré.
juce::NormalisableRange<float> taperRange (float lo, float hi, float b)
{
    return { lo, hi,
             [b] (float s, float e, float t) { return s + (e - s) * (std::pow (b, t) - 1.0f) / (b - 1.0f); },
             [b] (float s, float e, float v) { return std::log (1.0f + (std::clamp (v, s, e) - s) * (b - 1.0f) / (e - s)) / std::log (b); },
             {} };
}

juce::String hz (float v, int)
{
    if (v >= 1000.0f) return juce::String (v / 1000.0f, 2) + " kHz";
    return juce::String (v, v < 10.0f ? 2 : (v < 100.0f ? 1 : 0)) + " Hz";
}
juce::String sec (float v, int)  { return v < 1.0f ? juce::String (juce::roundToInt (v * 1000.0f)) + " ms" : juce::String (v, 2) + " s"; }
juce::String dial (float v, int) { return juce::String (v, 1); }
// Sans « + » devant les valeurs positives : certains outils de pilotage ne lisent pas « +4.0 » comme
// un nombre et refusaient toute valeur positive de « Quantité env. », « Osc 2 fréquence » et « Atténuateur »
juce::String bip (float v, int)  { return std::abs (v) < 0.05f ? juce::String ("0.0") : juce::String (v, 1); }
juce::String cents (float v, int) { return (v > 0.5f ? "+" : "") + juce::String (v, 0) + " ct"; }

const juce::Identifier cablesId { "cables" };

// Divisions de l'horloge quand le tempo vient de l'hôte, en noires
constexpr double divBeats[] = { 4.0, 2.0, 1.5, 1.0, 0.75, 2.0 / 3.0, 0.5, 0.375, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125 };
const char* const divNames[] = { "1/1", "1/2", "1/4 p", "1/4", "1/8 p", "1/4 t", "1/8", "1/16 p", "1/8 t", "1/16", "1/16 t", "1/32" };
// Vitesse libre de l'arpège : pas par seconde, avec la durée d'un pas
juce::String hzMs (float v, int)
{
    return juce::String (v, v < 10.0f ? 2 : 1) + " Hz / " + juce::String (juce::roundToInt (1000.0f / v)) + " ms";
}

// ── Préréglages d'usine (comme Six-Trente : des programmes que l'hôte voit, et un menu sur la façade) ──
// Chaque préréglage part du réglage de départ (tous les boutons à leur valeur par défaut, aucun câble),
// puis pose ses boutons et ses câbles. Les séquences de l'arp/séq et PLAY/HOLD ne sont pas touchés.
struct Programme
{
    const char* nom;
    std::vector<std::pair<const char*, float>> boutons;
    std::vector<Cable> cables;
};

const std::vector<Programme>& programmes()
{
    using namespace gm;
    static const std::vector<Programme> p {
        { "Réglage de départ", {}, {} },
        { "Basse ronde",
          { { "osc1Oct", 1 }, { "osc1Wave", 1 }, { "osc2Oct", 0 }, { "osc2Wave", 2 }, { "osc2Freq", -0.3f },
            { "mix1", 6 }, { "mix2", 5 }, { "cutoff", 350 }, { "res", 3 }, { "envAmt", 5 },
            { "attack", 0.002f }, { "decay", 0.35f }, { "sustain", 3 }, { "release", 0.15f }, { "reverb", 0 } }, {} },
        { "Basse synchro",
          { { "sync", 1 }, { "osc1Oct", 1 }, { "osc1Wave", 1 }, { "osc2Oct", 1 }, { "osc2Wave", 1 }, { "osc2Freq", 2 },
            { "mix1", 3 }, { "mix2", 7 }, { "cutoff", 900 }, { "res", 2 }, { "envAmt", 4 },
            { "attack", 0.002f }, { "decay", 0.25f }, { "sustain", 4 }, { "release", 0.1f }, { "reverb", 0 }, { "att", 2 } },
          // l'enveloppe, atténuée, balaie l'oscillateur 2 synchronisé
          { { EnvPosOut, AttIn }, { AttOut, Osc2PitchIn } } },
        { "Lead chantant",
          { { "osc2Freq", 0.12f }, { "mix1", 5 }, { "mix2", 5 }, { "cutoff", 1800 }, { "res", 2.5f }, { "envAmt", 3 },
            { "attack", 0.01f }, { "decay", 0.6f }, { "sustain", 7 }, { "release", 0.4f },
            { "glide", 3 }, { "legatoGlide", 1 }, { "reverb", 2.5f } }, {} },
        { "Lead creux",
          { { "osc1Wave", 2 }, { "osc2Oct", 2 }, { "osc2Wave", 3 }, { "osc2Freq", 0.05f }, { "mix1", 6 }, { "mix2", 3 },
            { "cutoff", 2400 }, { "res", 4 }, { "envAmt", 2 }, { "attack", 0.005f }, { "decay", 0.8f },
            { "sustain", 6 }, { "release", 0.3f }, { "reverb", 2 } }, {} },
        { "Nappe lente",
          { { "osc2Wave", 0 }, { "osc2Freq", 0.15f }, { "mix1", 5 }, { "mix2", 6 }, { "cutoff", 900 }, { "res", 1 },
            { "envAmt", 2 }, { "attack", 1.2f }, { "decay", 2.0f }, { "sustain", 8 }, { "release", 2.5f },
            { "lfoRate", 0.3f }, { "cutoffAmt", 2 }, { "pitchAmt", 0 }, { "modWheel", 4 }, { "reverb", 5 } }, {} },
        { "Percussion résonante",
          { { "osc1Wave", 0 }, { "mix1", 8 }, { "mix2", 0 }, { "cutoff", 400 }, { "res", 8 }, { "envAmt", 7 },
            { "kbdTrack", 2 }, { "attack", 0.001f }, { "decay", 0.18f }, { "sustain", 0 }, { "release", 0.18f },
            { "reverb", 3 } }, {} },
        { "Sifflet (filtre seul)",
          { { "mix1", 0 }, { "mix2", 0 }, { "cutoff", 1050 }, { "res", 10 }, { "envAmt", 0 }, { "kbdTrack", 2 },
            { "attack", 0.05f }, { "sustain", 10 }, { "release", 0.5f }, { "glide", 2 }, { "reverb", 3 } }, {} },
        { "Bourdon modulé",
          { { "vcaMode", 2 }, { "osc1Oct", 0 }, { "osc2Oct", 0 }, { "osc2Wave", 2 }, { "osc2Freq", 0.05f },
            { "cutoff", 400 }, { "res", 5 }, { "envAmt", 0 }, { "lfoRate", 0.15f }, { "cutoffAmt", 5 },
            { "pitchAmt", 0 }, { "modWheel", 10 }, { "reverb", 4 }, { "volume", 6 } }, {} },
        { "Cloche (FM linéaire)",
          { { "osc1Wave", 0 }, { "osc2Oct", 2 }, { "osc2Wave", 0 }, { "mix1", 0 }, { "mix2", 7 }, { "cutoff", 6000 },
            { "res", 0 }, { "envAmt", 0 }, { "attack", 0.001f }, { "decay", 1.2f }, { "sustain", 0 },
            { "release", 1.2f }, { "att", 4 }, { "reverb", 4 } },
          // l'oscillateur 1 module la fréquence de l'oscillateur 2, par l'atténuateur
          { { Osc1WaveOut, AttIn }, { AttOut, Osc2LinFmIn } } },
    };
    return p;
}
} // namespace

struct GrandmereProcessor::P
{
    struct V
    {
        int osc1Oct, osc1Wave, osc2Oct, osc2Wave, kbdTrack, vcaMode, lfoWave, bendRange, osc2Range,
            arpMode, arpDir, arpOct;
        bool sync, legatoGlide, arpPlay, arpHold;
        float osc2Freq, mix1, mix2, mixN, cutoff, res, envAmt, attack, decay, sustain, release,
              reverb, volume, lfoRate, pitchAmt, cutoffAmt, pwAmt, modWheel, hpfFreq, att,
              glide, fineTune, arpHz;
        int arpDiv;
        bool arpSync;
    } v {};
    float hpfG = 0.0f;

    // Les réglages, trouvés une fois pour toutes à la construction : processBlock ne les cherche plus
    // par leur nom à chaque bloc (une quarantaine de recherches dans la table de l'apvts)
    struct R
    {
        std::atomic<float> *osc1Oct, *osc1Wave, *osc2Oct, *osc2Wave, *sync, *osc2Freq, *mix1, *mix2, *mixN, *cutoff,
            *res, *envAmt, *kbdTrack, *attack, *decay, *sustain, *release, *vcaMode, *reverb, *volume, *lfoRate,
            *lfoWave, *pitchAmt, *cutoffAmt, *pwAmt, *modWheel, *hpfFreq, *att, *glide, *legatoGlide, *bendRange,
            *fineTune, *osc2Range, *arpHz, *arpDiv, *arpSync, *arpMode, *arpDir, *arpOct, *arpPlay, *arpHold;
    } r {};

    explicit P (juce::AudioProcessorValueTreeState& s)
    {
        auto raw = [&s] (const char* id)
        {
            auto* a = s.getRawParameterValue (id);
            jassert (a != nullptr);
            return a;
        };
        r = { raw ("osc1Oct"), raw ("osc1Wave"), raw ("osc2Oct"), raw ("osc2Wave"), raw ("sync"), raw ("osc2Freq"),
              raw ("mix1"), raw ("mix2"), raw ("mixN"), raw ("cutoff"), raw ("res"), raw ("envAmt"), raw ("kbdTrack"),
              raw ("attack"), raw ("decay"), raw ("sustain"), raw ("release"), raw ("vcaMode"), raw ("reverb"),
              raw ("volume"), raw ("lfoRate"), raw ("lfoWave"), raw ("pitchAmt"), raw ("cutoffAmt"), raw ("pwAmt"),
              raw ("modWheel"), raw ("hpfFreq"), raw ("att"), raw ("glide"), raw ("legatoGlide"), raw ("bendRange"),
              raw ("fineTune"), raw ("osc2Range"), raw ("arpHz"), raw ("arpDiv"), raw ("arpSync"), raw ("arpMode"),
              raw ("arpDir"), raw ("arpOct"), raw ("arpPlay"), raw ("arpHold") };
    }
};

juce::AudioProcessorValueTreeState::ParameterLayout GrandmereProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> ps;
    auto f = [&] (const char* id, const char* name, NormalisableRange<float> r, float def,
                  String (*fmt) (float, int))
    {
        ps.push_back (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, fr (name), r, def,
                                                             Attr().withStringFromValueFunction (fmt)));
    };
    auto c = [&] (const char* id, const char* name, std::initializer_list<String> items, int def)
    {
        ps.push_back (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, fr (name),
                                                              StringArray (items.begin(), (int) items.size()), def));
    };
    auto b = [&] (const char* id, const char* name, bool def)
    {
        ps.push_back (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, fr (name), def));
    };
    auto i = [&] (const char* id, const char* name, int lo, int hi, int def)
    {
        ps.push_back (std::make_unique<AudioParameterInt> (ParameterID { id, 1 }, fr (name), lo, hi, def));
    };
    const NormalisableRange<float> d10 { 0.0f, 10.0f }, b10 { -10.0f, 10.0f };

    // Oscillateurs
    c ("osc1Oct", "Osc 1 octave", { "32'", "16'", "8'", "4'" }, 2);
    c ("osc1Wave", "Osc 1 forme", { "Triangle", "Scie", fr ("Carré"), "Impulsion" }, 1);
    b ("sync", "Synchro", false);
    c ("osc2Oct", "Osc 2 octave", { "16'", "8'", "4'", "2'" }, 1);
    c ("osc2Wave", "Osc 2 forme", { "Triangle", "Scie", fr ("Carré"), "Impulsion" }, 1);
    f ("osc2Freq", "Osc 2 fréquence", b10, 0.0f, bip);
    // Mixeur
    f ("mix1", "Niveau osc 1", d10, 5.0f, dial);
    f ("mix2", "Niveau osc 2", d10, 5.0f, dial);
    f ("mixN", "Niveau bruit", d10, 0.0f, dial);
    // Filtre
    f ("cutoff", "Coupure", logRange (10.0f, 20000.0f), 1200.0f, hz);
    f ("res", "Résonance", d10, 2.0f, dial);
    f ("envAmt", "Quantité env.", b10, 4.0f, bip);
    c ("kbdTrack", "Suivi clavier", { "1:2", "Off", "1:1" }, 0);
    // Enveloppe
    // Courses calées sur la machine : cran 2 ≈ 150 ms d'attaque, ≈ 500 ms de déclin et de relâchement
    f ("attack", "Attaque", taperRange (0.001f, 10.0f, 103.0f), 0.005f, sec);
    f ("decay", "Déclin", taperRange (0.002f, 10.0f, 16.0f), 0.4f, sec);
    f ("sustain", "Maintien", d10, 6.0f, dial);
    f ("release", "Relâchement", taperRange (0.002f, 10.0f, 16.0f), 0.3f, sec);
    // Sortie
    c ("vcaMode", "Mode VCA", { "ENV", "KB RLS", "DRONE" }, 0);
    f ("reverb", "Ressort", d10, 2.0f, dial);
    f ("volume", "Volume", d10, 7.0f, dial);
    // Modulation
    f ("lfoRate", "Vitesse LFO", logRange (0.07f, 1300.0f), 5.0f, hz);
    c ("lfoWave", "Forme LFO", { "Sinus", "Scie", "Rampe", fr ("Carré") }, 0);
    f ("pitchAmt", "Qté hauteur", d10, 2.0f, dial);
    f ("cutoffAmt", "Qté coupure", d10, 0.0f, dial);
    f ("pwAmt", "Qté largeur", d10, 0.0f, dial);
    f ("modWheel", "Molette", d10, 0.0f, dial);
    // Utilitaires
    f ("hpfFreq", "Passe-haut", logRange (20.0f, 20000.0f), 200.0f, hz);
    f ("att", "Atténuateur", b10, 0.0f, bip);
    // Arpégiateur / séquenceur
    // SYNC allumé : division du tempo (hôte, ou tapé) ; éteint : vitesse continue en Hz
    b ("arpSync", "Sync arp/séq", true);
    f ("arpHz", "Vitesse libre arp/séq", logRange (0.1f, 50.0f), 4.0f, hzMs);
    ps.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "arpDiv", 1 }, fr ("Division arp/séq"),
                                                          StringArray (divNames, 12), 6));
    c ("arpMode", "Mode arp/séq", { "ARP", "SEQ", "REC" }, 0);
    c ("arpDir", "Direction", { "ORDR", "FWD/BKWD", "RNDM" }, 0);
    c ("arpOct", "Oct / séq", { "1", "2", "3" }, 0);
    b ("arpPlay", "Play", false);
    b ("arpHold", "Hold", false);
    // Jeu et réglages
    f ("glide", "Glissando", d10, 0.0f, dial);
    b ("legatoGlide", "Glissando legato", false);
    i ("bendRange", "Plage pitch bend", 0, 12, 2);
    f ("fineTune", "Accord fin", { -100.0f, 100.0f }, 0.0f, cents);
    i ("osc2Range", "Plage osc 2", 0, 18, 7);

    return { ps.begin(), ps.end() };
}

GrandmereProcessor::GrandmereProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Grandmere", createLayout()),
      p (std::make_unique<P> (apvts))
{
    held.reserve (128);
    apvts.state.setProperty (cablesId, "", nullptr);
}

GrandmereProcessor::~GrandmereProcessor() = default;

bool GrandmereProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

//==============================================================================
namespace
{
// Les câbles en texte (« 12-30,4-7 ») : chaque jeton vérifié (bornes, sens), les doublons écartés.
// Sert à l'état du projet et aux préréglages, qui peuvent venir d'ailleurs.
std::vector<Cable> lireCables (const juce::String& texte)
{
    std::vector<Cable> cables;
    for (auto& token : juce::StringArray::fromTokens (texte, ",", ""))
    {
        if (! token.contains ("-")) continue;
        const int a = token.upToFirstOccurrenceOf ("-", false, false).getIntValue();
        const int b = token.fromFirstOccurrenceOf ("-", false, false).getIntValue();
        int s, d;
        if (a >= 0 && b >= 0 && a < gm::NumJacks && b < gm::NumJacks && gm::orient (a, b, s, d)
            && std::find (cables.begin(), cables.end(), Cable { s, d }) == cables.end())
            cables.emplace_back (s, d);
    }
    return cables;
}
}

std::vector<Cable> GrandmereProcessor::getCables() const
{
    const juce::ScopedLock sl (etatLock);
    return lireCables (apvts.state.getProperty (cablesId).toString());
}

void GrandmereProcessor::setCables (const std::vector<Cable>& cables)
{
    juce::StringArray tokens;
    for (auto& [s, d] : cables)
        tokens.add (juce::String (s) + "-" + juce::String (d));
    // routage poussé sous le verrou : un rechargement d'état sur un autre fil ne peut pas s'intercaler
    // entre l'écriture et le routage (le moteur jouerait d'autres câbles que ceux affichés)
    const juce::ScopedLock sl (etatLock);
    apvts.state.setProperty (cablesId, tokens.joinIntoString (","), nullptr);
    pushRouting (cables);
}

int GrandmereProcessor::largeurMemorisee (int parDefaut) const
{
    const juce::ScopedLock sl (etatLock);
    return (int) apvts.state.getProperty ("largeurFenetre", parDefaut);
}

void GrandmereProcessor::memoriserLargeur (int largeur)
{
    const juce::ScopedLock sl (etatLock);
    apvts.state.setProperty ("largeurFenetre", largeur, nullptr);
}

void GrandmereProcessor::pushRouting (const std::vector<Cable>& cables)
{
    Routing r;
    for (size_t c = 0; c < cables.size(); ++c)
    {
        const auto [s, d] = cables[c];
        if (s < 0 || d < 0 || s >= gm::NumJacks || d >= gm::NumJacks) continue;
        if (std::find (cables.begin(), cables.begin() + (std::ptrdiff_t) c, cables[c]) != cables.begin() + (std::ptrdiff_t) c)
            continue; // doublon : déjà compté
        const int src = gm::kindOf (s) == gm::JackKind::Mult ? (int) gm::NumJacks : s;
        if (gm::kindOf (d) == gm::JackKind::Mult)
        {
            if (src != gm::NumJacks && r.multCount < Routing::maxSrc) r.multSrc[(size_t) r.multCount++] = src;
        }
        else if (r.count[(size_t) d] < Routing::maxSrc)
        {
            if (r.count[(size_t) d] == 0) r.dests[(size_t) r.numDests++] = d;
            r.src[(size_t) d][(size_t) r.count[(size_t) d]++] = src;
        }
    }
    const juce::SpinLock::ScopedLockType lock (routingLock);
    pendingRouting = r;
    routingDirty = true;
}

//==============================================================================
void GrandmereProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    hostRate = sampleRate;
    // Le moteur tourne entre 176,4 et 192 kHz quelle que soit la fréquence de l'hôte, comme Neuf :
    // ×4 jusqu'à 50 kHz, ×2 jusqu'à 100 kHz, ×1 au-delà. À 44,1 et 48 kHz, rien ne change.
    overOrder = sampleRate <= 50000.0 ? 2 : (sampleRate <= 100000.0 ? 1 : 0);
    overFactor = 1 << overOrder;
    fs = (float) (sampleRate * overFactor);
    const int cap = std::max (samplesPerBlock, 32);
    work.setSize (2, cap);
    wetBuf.assign ((size_t) cap, 0.0f);
    oversampler = std::make_unique<juce::dsp::Oversampling<float>> (
        2, (size_t) overOrder, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true);
    oversampler->initProcessing ((size_t) cap);
    // le retard des filtres de demi-bande (montée + descente), annoncé à l'hôte comme Huit et Neuf
    setLatencySamples ((int) std::lround (oversampler->getLatencyInSamples()));
    spring.prepare (sampleRate);
    ladder.prepare (fs);
    // toute la voix repart au repos (un état empoisonné ne survit pas à une nouvelle préparation)
    osc1 = {}; osc2 = {}; lfo = {}; hpf = {}; linFmBlock = {}; env = {};
    ins.fill (0.0f);
    kbRelease = 0.0f;
    envGate = lfoSyncHigh = false; // la porte du clavier reste ce qu'elle est : l'enveloppe repartira
    vca902.loi = vcaLoi;
    osc1.circuit = osc2.circuit = true; // formes tirées du SPICE de l'oscillateur d'origine
    vca902.reset();
    smooth = 1.0f - std::exp (-1.0f / (0.005f * fs));
    coefOct = std::numeric_limits<float>::quiet_NaN(); // la fréquence interne a pu changer
    sCutoffOct = std::log2 (param ("cutoff"));
    sRes = param ("res") / 10.0f * 4.6f;
    sMix1 = param ("mix1") / 10.0f * 2.2f;
    sMix2 = param ("mix2") / 10.0f * 2.2f;
    sMixN = param ("mixN") / 10.0f * 2.2f;
    sVol = param ("volume") / 10.0f;
    sRevMix = param ("reverb") / 10.0f;
    dcX = dcY = 0.0f;
    outs.fill (0.0f);
    pushRouting (getCables());
}

void GrandmereProcessor::directOn (int note, bool othersHeld)
{
    targetPitch = (float) note;
    if (! othersHeld)
    {
        // Glissando legato : pas de glissement sur une note détachée
        if (p->v.legatoGlide || p->v.glide <= 0.05f) pitch = targetPitch;
        // Porte retombée et relevée au même instant (notes collées d'un clip : la fin de l'une et le
        // début de la suivante sur le même échantillon) : la vraie machine voit la porte retomber un
        // court instant et relance l'enveloppe ; ici le moteur ne verrait jamais le front
        if (gateFell) retrig = true;
        gate = true; // une note liée garde la porte ouverte : l'enveloppe n'est pas relancée
    }
}

void GrandmereProcessor::directOff()
{
    if (held.empty()) { gate = false; gateFell = true; }
    else targetPitch = (float) held.back(); // priorité à la dernière note
}

void GrandmereProcessor::VoiceTarget::stepOn (int note, bool legato)
{
    auto& o = owner;
    o.targetPitch = (float) note;
    if (! legato)
    {
        if (o.p->v.legatoGlide || o.p->v.glide <= 0.05f) o.pitch = o.targetPitch;
        o.retrig = o.gate || o.gateFell; // porte ouverte, ou retombée dans l'instant : relancer l'enveloppe
    }
    o.gate = true;
}

void GrandmereProcessor::pressButton (int which)
{
    if ((int) param ("arpMode") == gm::ArpSeq::Rec)
    {
        (which == 0 ? tieReq : which == 1 ? restReq : accentReq).fetch_add (1);
        return;
    }
    if (which < 2)
    {
        auto* prm = apvts.getParameter (which == 0 ? "arpPlay" : "arpHold");
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->getValue() > 0.5f ? 0.0f : 1.0f);
        prm->endChangeGesture();
        return;
    }
    // TAP : en SYNC, fixe le tempo interne (sans effet quand le tempo vient de l'hôte) ;
    // hors SYNC, un tap = un pas
    const bool syncMode = param ("arpSync") > 0.5f;
    if (syncMode && hostTempo) return;
    const double now = juce::Time::getMillisecondCounterHiRes();
    if (! taps.empty() && now - taps.back() > 2000.0) taps.clear();
    taps.push_back (now);
    if (taps.size() > 4) taps.erase (taps.begin());
    if (taps.size() >= 3)
    {
        const double perTap = (taps.back() - taps.front()) / (double) (taps.size() - 1); // ms
        if (syncMode)
            tapBpm = (float) juce::jlimit (20.0, 300.0, 60000.0 / perTap);
        else
        {
            auto* prm = apvts.getParameter ("arpHz");
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (prm->convertTo0to1 ((float) juce::jlimit (0.1, 50.0, 1000.0 / perTap)));
            prm->endChangeGesture();
        }
    }
}

void GrandmereProcessor::handleMidi (const juce::MidiMessage& m)
{
    if (m.isNoteOn())
    {
        const int note = m.getNoteNumber();
        const bool others = ! held.empty();
        held.erase (std::remove (held.begin(), held.end(), note), held.end());
        held.push_back (note);
        velocity = m.getFloatVelocity();
        if (arp.consumes())
            arp.keyDown (note, others, voiceTarget);
        else
        {
            if (arp.recording()) arp.record (note, others); // tenir une note en jouant la suivante = liaison
            directOn (note, others);
        }
    }
    else if (m.isNoteOff())
    {
        held.erase (std::remove (held.begin(), held.end(), m.getNoteNumber()), held.end());
        if (arp.consumes()) arp.keyUp (m.getNoteNumber(), ! held.empty(), voiceTarget);
        else directOff();
    }
    else if (m.isPitchWheel())
    {
        bend = (float) (m.getPitchWheelValue() - 8192) / 8192.0f;
    }
    else if (m.isController() && m.getControllerNumber() == 1)
    {
        modCC = (float) m.getControllerValue() / 127.0f;
    }
    else if (m.isAllNotesOff() || m.isAllSoundOff())
    {
        held.clear();
        gate = false;
    }
}

void GrandmereProcessor::renderVoice (float* dryOut, float* revOut, int n)
{
    using namespace gm;
    const auto& v = p->v;
    const auto& r = routing;
    const float relCoef = Adsr::coef (v.release, fs, 4.6f);
    const float fastCoef = Adsr::coef (0.001f, fs, 4.6f);

    // Glissando à vitesse constante (LCR, réglage d'usine) : de 4 ms à 4 s par octave
    const float glideTime = v.glide <= 0.05f ? 0.0f : 0.004f * std::pow (1000.0f, v.glide / 10.0f);
    const float glideStep = glideTime > 0.0f ? 12.0f / (glideTime * fs) : 1000.0f;

    const float track = v.kbdTrack == 0 ? 0.5f : (v.kbdTrack == 1 ? 0.0f : 1.0f);
    const float mod = std::max (v.modWheel / 10.0f, modCC);
    const float pitchDepth = 12.0f * (v.pitchAmt / 10.0f) * (v.pitchAmt / 10.0f) * mod;
    const float cutoffDepth = 4.0f * (v.cutoffAmt / 10.0f) * mod;
    const float pwDepth = 0.45f * (v.pwAmt / 10.0f) * mod;

    const float o1Shift = 12.0f * (float) (v.osc1Oct - 2);   // 32' = -2 oct, 8' = 0
    const float o2Shift = 12.0f * (float) (v.osc2Oct - 1)    // 16' = -1 oct, 8' = 0
                        + v.osc2Freq / 10.0f * (v.sync ? 24.0f : (float) v.osc2Range);
    const auto w1 = (Wave) v.osc1Wave;
    const auto w2 = (Wave) v.osc2Wave;
    const auto lw = (LfoWave) v.lfoWave;
    const float bendSt = std::clamp (bend + uiBend.load (std::memory_order_relaxed), -1.0f, 1.0f) * (float) v.bendRange;
    const float fine = v.fineTune / 100.0f;
    const float att = v.att / 10.0f;

    const float tCut = std::log2 (v.cutoff);
    const float tRes = v.res / 10.0f * 4.6f;
    const float tMix1 = v.mix1 / 10.0f * 2.2f, tMix2 = v.mix2 / 10.0f * 2.2f, tMixN = v.mixN / 10.0f * 2.2f;
    const float fcMax = 0.45f * fs;
    const float accentDecay = std::exp (-1.0f / (0.06f * fs));
    const float linFmG = std::tan (pi * 2.0f / fs);

    const bool pMix1 = r.count[MixOsc1In] > 0, pMix2 = r.count[MixOsc2In] > 0, pMixN = r.count[MixNoiseIn] > 0;
    const bool pFilt = r.count[FiltIn] > 0, pTrig = r.count[TrigIn] > 0, pVca = r.count[VcaIn] > 0;
    const bool pVcaAmt = r.count[VcaAmtIn] > 0, pRev = r.count[ReverbIn] > 0, pAtt = r.count[AttIn] > 0;

    // Le sinus du LFO n'est calculé que si quelqu'un l'écoute (molette de modulation ouverte, ou sa
    // prise branchée) : sinon il serait multiplié par zéro. Sa phase avance quand même.
    bool lfoBranche = false;
    for (int k = 0; k < r.multCount; ++k) lfoBranche = lfoBranche || r.multSrc[(size_t) k] == ModWaveOut;
    for (int d = 0; d < r.numDests; ++d)
    {
        const int j = r.dests[(size_t) d];
        for (int k = 0; k < r.count[(size_t) j]; ++k) lfoBranche = lfoBranche || r.src[(size_t) j][(size_t) k] == ModWaveOut;
    }
    const bool lfoEcoute = lfoBranche || pitchDepth != 0.0f || cutoffDepth != 0.0f || pwDepth != 0.0f;

    for (int i = 0; i < n; ++i)
    {
        // Les câbles transportent les tensions de l'échantillon précédent. Seules les entrées branchées
        // sont recalculées : les autres restent à 0 V (remises à zéro quand le routage change).
        // Les rails : une boucle de patch qui gagne plus qu'elle ne perd (le multiple additionne ses
        // sources) bute à ±50 V au lieu de partir à l'infini, et un NaN retombe à 0 V. Aucun patch
        // raisonnable n'approche ces tensions : le son ne change pas.
        auto rails = [] (float u) { return u == u ? std::clamp (u, -50.0f, 50.0f) : 0.0f; };
        float mult = 0.0f;
        for (int k = 0; k < r.multCount; ++k) mult += outs[(size_t) r.multSrc[(size_t) k]];
        outs[NumJacks] = rails (mult);
        for (int d = 0; d < r.numDests; ++d)
        {
            const int j = r.dests[(size_t) d];
            float sum = 0.0f;
            for (int k = 0; k < r.count[(size_t) j]; ++k) sum += outs[(size_t) r.src[(size_t) j][(size_t) k]];
            ins[(size_t) j] = rails (sum);
        }

        // Clavier, arpégiateur, séquenceur
        arp.tick (beatInc, accentDecay, voiceTarget);
        if (gate) // glissando « gated » : il ne progresse que touche enfoncée
            pitch = pitch < targetPitch ? std::min (pitch + glideStep, targetPitch)
                                        : std::max (pitch - glideStep, targetPitch);
        outs[KbOut] = (pitch - 60.0f) / 12.0f;   // 1 V/oct, 0 V sur le do central
        outs[GateOut] = gate ? 8.0f : 0.0f;
        // En lecture de séquence, KB VEL OUT sort l'enveloppe d'accent
        outs[KbVelOut] = arp.sequencing() ? 5.0f * arp.accentLevel() : velocity * 5.0f;

        sCutoffOct += (tCut - sCutoffOct) * smooth;
        sRes += (tRes - sRes) * smooth;
        sMix1 += (tMix1 - sMix1) * smooth;
        sMix2 += (tMix2 - sMix2) * smooth;
        sMixN += (tMixN - sMixN) * smooth;

        // Modulation
        const bool syncHigh = ins[ModSyncIn] > 3.0f;
        if (syncHigh && ! lfoSyncHigh) lfo.restart();
        lfoSyncHigh = syncHigh;
        const float lfoOut = lfo.tick (lw, v.lfoRate * std::exp2 (std::clamp (ins[ModRateIn], -5.0f, 5.0f)), fs, lfoEcoute);
        outs[ModWaveOut] = 5.0f * lfoOut;
        outs[ShOut] = 5.0f * lfo.sh;

        // Oscillateurs
        const float base = pitch + bendSt + fine + lfoOut * pitchDepth - 69.0f;
        const float f1 = 440.0f * std::exp2 ((base + o1Shift + 12.0f * ins[Osc1PitchIn] + 0.03f * drift1.tick (fs)) / 12.0f);
        float f2 = 440.0f * std::exp2 ((base + o2Shift + 12.0f * ins[Osc2PitchIn] + 0.03f * drift2.tick (fs)) / 12.0f);
        const float fm = linFmBlock.process (ins[Osc2LinFmIn], linFmG); // entrée couplée en alternatif
        f2 *= std::max (0.0f, 1.0f + fm / 5.0f);
        osc1.dt = std::min (f1 / fs, 0.45f);
        osc2.dt = std::clamp (f2 / fs, 0.0f, 0.45f);
        osc1.f0 = f1;
        osc2.f0 = f2;

        const float pwm = lfoOut * pwDepth;
        const float a1 = osc1.tick (w1, pwm + 0.09f * ins[Osc1PwmIn]);
        const float a2 = osc2.tick (w2, pwm);
        if (v.sync && osc1.wrapped && osc1.dt > 0.0f)
            osc2.phase = std::min (osc1.phase * (osc2.dt / osc1.dt), 0.999f);
        outs[Osc1WaveOut] = 5.0f * a1;
        outs[Osc2WaveOut] = 5.0f * a2;

        // Mixeur (une prise branchée remplace la source précâblée)
        const float s1 = pMix1 ? ins[MixOsc1In] / 5.0f : a1;
        const float s2 = pMix2 ? ins[MixOsc2In] / 5.0f : a2;
        // Le souffle de fond (-80 dB) suffit à amorcer l'auto-oscillation, comme en analogique
        const float sn = pMixN ? ins[MixNoiseIn] / 5.0f : noise.next();
        float x = sMix1 * s1 + sMix2 * s2 + sMixN * sn + 1.0e-4f * noise.next();
        // Le mélangeur à transistors du CP3 (panneau modèle 3, manuel de service du système modulaire
        // d'origine ; papier de recherche, partie CP3) : linéaire jusqu'à 90 % de sa butée, puis un raccord
        // parabolique jusqu'à la butée franche. Butées asymétriques : +6,5 V en haut, −5,6 V en bas (1 = 5 V).
        auto cote = [] (float v, float b)
        {
            const float k = 0.1f, s = (1.0f - k) * b, e = (1.0f + k) * b;
            if (v <= s) return v;
            if (v >= e) return b;
            const float t = v - s, w = e - s;
            return s + t - t * t / (2.0f * w);
        };
        x = x >= 0.0f ? cote (x, 1.30f) : -cote (-x, 1.12f);
        outs[MixOut] = 5.0f * x;

        // Utilitaires
        outs[HpfOut] = hpf.process (ins[HpfIn], p->hpfG);
        outs[AttOut] = (pAtt ? ins[AttIn] : 8.0f) * att; // sans câble : +8 V continus

        // Enveloppe
        const bool g = pTrig ? ins[TrigIn] > 2.3f : gate;
        if ((g && ! envGate) || (g && retrig)) env.gateOn();
        retrig = false;
        gateFell = false;
        if (! g && envGate) env.gateOff();
        envGate = g;
        const float e = env.tick();
        outs[EnvPosOut] = 8.0f * e;
        outs[EnvNegOut] = -8.0f * e;

        // Filtre
        const float envAmt = std::clamp (v.envAmt / 10.0f + ins[EnvAmtIn] / 8.0f, -1.0f, 1.0f);
        const float oct = sCutoffOct + track * (pitch - 60.0f) / 12.0f + 6.0f * envAmt * e
                        + cutoffDepth * lfoOut + ins[CutoffIn];
        // réglage « d'usine » : à résonance maximale, l'auto-oscillation tombe 30 cents sous la coupure
        // demandée vers 1 kHz (courants de base, saturation, couplage à 23 Hz) ; on la remonte
        constexpr float filterTrim = 1.0172f;
        // Au repos et sur le maintien, la coupure ne bouge pas : exp2 (34 ns sous MSVC) et tan ne sont
        // refaits que quand oct change (même calcul, même valeur)
        if (oct != coefOct)
        {
            coefOct = oct;
            const float fc = std::clamp (std::exp2 (oct) * filterTrim, 8.0f, fcMax);
            coefG = std::tan (pi * fc / fs);
        }
        const float y = ladder.process (pFilt ? ins[FiltIn] / 5.0f : x, coefG, sRes);
        outs[FiltOut] = 5.0f * y;

        // VCA
        kbRelease = g ? 1.0f + (kbRelease - 1.0f) * fastCoef : kbRelease * relCoef;
        float amp = v.vcaMode == 0 ? e : (v.vcaMode == 1 ? kbRelease : 1.0f);
        if (pVcaAmt)
            amp = v.vcaMode == 2 ? std::max (0.0f, ins[VcaAmtIn]) / 8.0f : amp * ins[VcaAmtIn] / 8.0f;
        const float vca = vca902.process (pVca ? ins[VcaIn] / 5.0f : y, amp);

        dryOut[i] = vca;
        revOut[i] = pRev ? ins[ReverbIn] / 5.0f : vca;
    }
}

void GrandmereProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int total = buffer.getNumSamples();
    keyboardState.processNextMidiBuffer (midi, 0, total, true);

    {
        const juce::SpinLock::ScopedTryLockType lock (routingLock);
        // les entrées débranchées retombent à 0 V ; renderVoice ne recalcule ensuite que les branchées
        if (lock.isLocked() && routingDirty) { routing = pendingRouting; routingDirty = false; ins.fill (0.0f); }
    }

    auto& v = p->v;
    const auto& r = p->r;
    v.osc1Oct = (int) r.osc1Oct->load();   v.osc1Wave = (int) r.osc1Wave->load();
    v.osc2Oct = (int) r.osc2Oct->load();   v.osc2Wave = (int) r.osc2Wave->load();
    v.sync = r.sync->load() > 0.5f;        v.osc2Freq = r.osc2Freq->load();
    v.mix1 = r.mix1->load();               v.mix2 = r.mix2->load();          v.mixN = r.mixN->load();
    v.cutoff = r.cutoff->load();           v.res = r.res->load();
    v.envAmt = r.envAmt->load();           v.kbdTrack = (int) r.kbdTrack->load();
    v.attack = r.attack->load();           v.decay = r.decay->load();
    v.sustain = r.sustain->load();         v.release = r.release->load();
    v.vcaMode = (int) r.vcaMode->load();   v.reverb = r.reverb->load();      v.volume = r.volume->load();
    v.lfoRate = r.lfoRate->load();         v.lfoWave = (int) r.lfoWave->load();
    v.pitchAmt = r.pitchAmt->load();       v.cutoffAmt = r.cutoffAmt->load(); v.pwAmt = r.pwAmt->load();
    v.modWheel = r.modWheel->load();
    v.hpfFreq = r.hpfFreq->load();         v.att = r.att->load();
    v.glide = r.glide->load();             v.legatoGlide = r.legatoGlide->load() > 0.5f;
    v.bendRange = (int) r.bendRange->load(); v.fineTune = r.fineTune->load();
    v.osc2Range = (int) r.osc2Range->load();
    v.arpHz = r.arpHz->load();             v.arpDiv = (int) r.arpDiv->load();
    v.arpSync = r.arpSync->load() > 0.5f;  v.arpMode = (int) r.arpMode->load();
    v.arpDir = (int) r.arpDir->load();     v.arpOct = (int) r.arpOct->load();
    v.arpPlay = r.arpPlay->load() > 0.5f;  v.arpHold = r.arpHold->load() > 0.5f;

    // Tempo : celui de l'hôte s'il en donne un, sinon le tempo tapé
    double bpm = tapBpm.load();
    bool fromHost = false, playing = false;
    double ppq = 0.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm(); b && *b > 0.0) { bpm = *b; fromHost = true; }
            playing = pos->getIsPlaying();
            if (auto q = pos->getPpqPosition()) ppq = *q;
        }
    hostTempo = fromHost;
    // SYNC : l'horloge compte en noires et RATE choisit la division ;
    // libre : elle compte en pas, à la vitesse continue du bouton
    const bool locked = v.arpSync && fromHost && playing;
    beatInc = v.arpSync ? bpm / 60.0 / (double) fs : (double) v.arpHz / (double) fs;
    if (locked) arp.syncBeat (ppq);

    for (int n = tieReq.load(); tieSeen != n; ++tieSeen) arp.tie();
    for (int n = restReq.load(); restSeen != n; ++restSeen) arp.rest();
    for (int n = accentReq.load(); accentSeen != n; ++accentSeen) arp.accent();

    gm::ArpSeq::Settings as;
    as.mode = (gm::ArpSeq::Mode) v.arpMode;
    as.dir = (gm::ArpSeq::Dir) v.arpDir;
    as.octSeq = v.arpOct;
    as.play = v.arpPlay;
    as.hold = v.arpHold;
    as.keysHeld = ! held.empty();
    as.locked = locked;
    as.stepBeats = v.arpSync ? divBeats[juce::jlimit (0, 11, v.arpDiv)] : 1.0;
    arp.update (as, voiceTarget);
    const bool consuming = arp.consumes();
    if (wasConsuming && ! consuming) // retour au clavier direct
    {
        gate = ! held.empty();
        if (gate) targetPitch = (float) held.back();
    }
    else if (! wasConsuming && consuming && gate && ! arp.isRunning())
    {
        // PLAY allumé touche tenue : la porte ouverte par le clavier direct n'appartient pas à l'arpège,
        // qui ne la refermerait jamais (note bloquée au relâché)
        gate = false;
        gateFell = true;
    }
    wasConsuming = consuming;

    env.set (v.attack, v.decay, v.sustain / 10.0f, v.release, fs);
    p->hpfG = std::tan (gm::pi * std::min (v.hpfFreq, 0.45f * fs) / fs);

    const float hostSmooth = 1.0f - std::exp (-1.0f / (0.01f * (float) hostRate));
    const float tVol = (v.volume / 10.0f) * (v.volume / 10.0f);
    const float tRev = v.reverb / 10.0f;
    const float dcR = 1.0f - 2.0f * gm::pi * 10.0f / (float) hostRate;
    constexpr float outGain = 1.0f, wetGain = 1.6f;

    const int cap = work.getNumSamples();
    auto events = midi.cbegin();

    for (int start = 0; start < total; start += cap)
    {
        const int n = std::min (cap, total - start);
        juce::dsp::AudioBlock<float> block (work);
        auto sub = block.getSubBlock (0, (size_t) n);
        // renderVoice réécrit tout le tampon suréchantillonné : la montée filtrait du silence pour rien.
        // On ne lui passe plus qu'un échantillon de silence, le temps qu'elle rende ses tampons : son état
        // reste à zéro comme avant, et la descente lit ce que renderVoice écrit (identique au bit près).
        // Un échantillon et non zéro : JUCE refuse un bloc vide (une assertion par voie en débogage).
        work.clear (0, 1);
        auto up = oversampler->processSamplesUp (sub.getSubBlock (0, 1));
        float* dry = up.getChannelPointer (0);
        float* rev = up.getChannelPointer (1);

        int pos = 0;
        for (; events != midi.cend(); ++events)
        {
            const auto meta = *events;
            const int t = meta.samplePosition - start;
            if (t >= n) break;
            const int at = std::max (t, 0);
            if (at > pos) { renderVoice (dry + pos * overFactor, rev + pos * overFactor, (at - pos) * overFactor); pos = at; }
            handleMidi (meta.getMessage());
        }
        if (pos < n) renderVoice (dry + pos * overFactor, rev + pos * overFactor, (n - pos) * overFactor);

        oversampler->processSamplesDown (sub);

        const float* d = work.getReadPointer (0);
        const float* rv = work.getReadPointer (1);
        // le ressort, pour tout le bloc d'un coup (par paquets : identique au bit près, voir Dsp.h)
        float* wet = wetBuf.data();
        // REVERB à zéro et son fondu achevé (−120 dB) : le ressort ne s'entend plus, on ne le calcule
        // plus (il pèse lourd : 160 passe-tout par échantillon). Vidé une fois à la coupure.
        if (tRev == 0.0f && sRevMix < 1.0e-6f)
        {
            if (! ressortCoupe) { spring.vider(); ressortCoupe = true; }
            std::fill (wet, wet + n, 0.0f);
        }
        else
        {
            ressortCoupe = false;
            spring.process (rv, wet, n);
        }
        for (int i = 0; i < n; ++i)
        {
            sVol += (tVol - sVol) * hostSmooth;
            sRevMix += (tRev - sRevMix) * hostSmooth;
            float y = (d[i] * (1.0f - sRevMix) + wet[i] * wetGain * sRevMix) * sVol * (ressortInverse ? -outGain : outGain);
            const float hp = y - dcX + dcR * dcY; // coupe la composante continue
            dcX = y; dcY = hp;
            for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
                buffer.setSample (ch, start + i, hp);
        }
    }
    // Les événements d'un bloc vide (l'hôte en envoie) ou placés au-delà de la fin : lus quand même,
    // sinon un relâché de touche se perd et la note reste bloquée
    for (; events != midi.cend(); ++events)
        handleMidi ((*events).getMessage());
    stepFlash = arp.stepCounter();
}

int GrandmereProcessor::getNumPrograms() { return (int) programmes().size(); }
const juce::String GrandmereProcessor::getProgramName (int i)
{
    return juce::isPositiveAndBelow (i, getNumPrograms()) ? fr (programmes()[(size_t) i].nom) : juce::String();
}
void GrandmereProcessor::setCurrentProgram (int i)
{
    if (! juce::isPositiveAndBelow (i, getNumPrograms())) return;
    programme = i;
    const auto& pr = programmes()[(size_t) i];
    std::map<juce::String, double> valeurs;
    for (auto& [id, v] : pr.boutons) valeurs[id] = v;
    appliquerPatch (valeurs, pr.cables);
    prereglageCourant = {};
}

// ── Préréglages de l'utilisateur ──
juce::File GrandmereProcessor::dossierPrereglages()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
        .getChildFile ("Analogue Touch").getChildFile (fr ("Grand-mère")).getChildFile (fr ("Préréglages"));
}

juce::Array<juce::File> GrandmereProcessor::mesPrereglages() const
{
    auto fichiers = dossierPrereglages().findChildFiles (juce::File::findFiles, false, juce::String ("*") + extensionPrereglage);
    struct ParNom { int compareElements (const juce::File& a, const juce::File& b) const
        { return a.getFileNameWithoutExtension().compareNatural (b.getFileNameWithoutExtension()); } } tri;
    fichiers.sort (tri);
    return fichiers;
}

namespace
{
bool horsPrereglage (const juce::String& id) { return id == "arpPlay" || id == "arpHold"; }

// Un fichier de préréglage peut venir de n'importe où : on refuse d'emblée ce qui ne ressemble pas à
// un préréglage (trop gros, ou imbriqué au point de faire déborder la pile du lecteur XML de JUCE,
// qui est récursif ; un vrai préréglage a deux niveaux)
bool lisiblePrereglage (const juce::String& texte)
{
    int niveau = 0;
    for (auto p = texte.getCharPointer(); ! p.isEmpty(); ++p)
    {
        const auto suite = *(p + 1);
        if (*p == '/' && suite == '>') --niveau;      // <PARAM ... />
        if (*p != '<') continue;
        if (suite == '/') --niveau;                    // </CABLES>
        else if (suite != '?' && suite != '!' && ++niveau > 16) return false;
    }
    return true;
}
}

void GrandmereProcessor::appliquerPatch (const std::map<juce::String, double>& valeurs, const std::vector<Cable>& cables)
{
    for (auto* prm : getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
        {
            const auto id = r->getParameterID();
            if (horsPrereglage (id)) continue;
            float norm = r->getDefaultValue();
            const auto it = valeurs.find (id);
            if (it != valeurs.end() && std::isfinite (it->second))
                norm = r->convertTo0to1 (r->getNormalisableRange().getRange().clipValue ((float) it->second));
            if (! std::isfinite (norm)) norm = r->getDefaultValue();
            if (norm != r->getValue()) r->setValueNotifyingHost (norm); // une seule fois, la valeur finale
        }
    setCables (cables);
}

void GrandmereProcessor::assainirParametres()
{
    for (auto* prm : getParameters())
        if (! std::isfinite (prm->getValue()))
            prm->setValueNotifyingHost (prm->getDefaultValue());
}

bool GrandmereProcessor::enregistrerPrereglage (const juce::File& fichier)
{
    juce::XmlElement racine ("PREREGLAGE_GRANDMERE");
    racine.setAttribute ("version", 1);
    racine.setAttribute ("nom", fichier.getFileNameWithoutExtension());
    for (auto* prm : getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
            if (! horsPrereglage (r->getParameterID()))
            {
                auto* e = racine.createNewChildElement ("PARAM");
                e->setAttribute ("id", r->getParameterID());
                e->setAttribute ("valeur", (double) r->convertFrom0to1 (r->getValue()));
            }
    {
        const juce::ScopedLock sl (etatLock);
        racine.createNewChildElement ("CABLES")->addTextElement (apvts.state.getProperty (cablesId).toString());
    }
    if (! fichier.getParentDirectory().createDirectory()) return false;
    if (! racine.writeTo (fichier)) return false;
    prereglageCourant = fichier.getFileNameWithoutExtension();
    return true;
}

bool GrandmereProcessor::chargerPrereglage (const juce::File& fichier)
{
    if (! fichier.existsAsFile() || fichier.getSize() > 256 * 1024) return false; // un préréglage fait ~3 Ko
    const auto texte = fichier.loadFileAsString();
    if (! lisiblePrereglage (texte)) return false;
    auto xml = juce::XmlDocument::parse (texte);
    if (xml == nullptr || ! xml->hasTagName ("PREREGLAGE_GRANDMERE")) return false;
    std::map<juce::String, double> valeurs;
    for (auto* e : xml->getChildWithTagNameIterator ("PARAM"))
        valeurs[e->getStringAttribute ("id")] = e->getDoubleAttribute ("valeur", std::numeric_limits<double>::quiet_NaN());
    const auto* c = xml->getChildByName ("CABLES");
    appliquerPatch (valeurs, lireCables (c != nullptr ? c->getAllSubText() : juce::String()));
    prereglageCourant = fichier.getFileNameWithoutExtension();
    return true;
}

juce::AudioProcessorEditor* GrandmereProcessor::createEditor() { return new GrandmereEditor (*this); }

void GrandmereProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    // Appelé par l'hôte sur son propre fil : on écrit les séquences dans la copie, jamais dans l'état
    // vivant que l'interface modifie au même moment
    juce::ValueTree copie;
    {
        const juce::ScopedLock sl (etatLock);
        copie = apvts.copyState();
    }
    for (int i = 0; i < 3; ++i)
        copie.setProperty ("seq" + juce::String (i), arp.toString (i), nullptr);
    if (auto xml = copie.createXml())
        copyXmlToBinary (*xml, dest);
}

void GrandmereProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            // une valeur non finie (« nan ») est retirée avant d'atteindre le moteur : le réglage garde
            // alors sa valeur courante, puis assainirParametres rattrape ce qui passerait quand même
            for (auto* e : xml->getChildWithTagNameIterator ("PARAM"))
                if (e->hasAttribute ("value") && ! std::isfinite (e->getDoubleAttribute ("value")))
                    e->removeAttribute ("value");
            {
                const juce::ScopedLock sl (etatLock);
                apvts.replaceState (juce::ValueTree::fromXml (*xml));
            }
            assainirParametres(); // un projet abîmé ne doit pas empoisonner la voix (NaN)
            pushRouting (getCables());
            for (int i = 0; i < 3; ++i)
                arp.fromString (i, apvts.state.getProperty ("seq" + juce::String (i)).toString());
            prereglageCourant = {};
        }
}

#ifndef GRANDMERE_NO_PLUGIN_ENTRY
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GrandmereProcessor(); }
#endif
