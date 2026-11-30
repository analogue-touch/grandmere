#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <map>
#include "Dsp.h"
#include "Jacks.h"
#include "ArpSeq.h"

inline juce::String fr (const char* utf8) { return juce::String::fromUTF8 (utf8); }

using Cable = std::pair<int, int>; // (source, destination), voir gm::orient

class GrandmereProcessor : public juce::AudioProcessor
{
public:
    GrandmereProcessor();
    ~GrandmereProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    // Contourné par l'hôte : le silence, comme la version de base de JUCE. Un instrument n'a pas d'entrée à
    // retarder ; la version de base lèverait une assertion à chaque bloc en débogage (latence annoncée).
    // Les notes reçues pendant le contournement sont tout de même lues : une touche lâchée à ce moment-là
    // ne reste pas coincée au retour.
    void processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override
    {
        keyboardState.processNextMidiBuffer (midi, 0, buffer.getNumSamples(), true);
        for (const auto meta : midi) handleMidi (meta.getMessage());
        for (int ch = getMainBusNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
            buffer.clear (ch, 0, buffer.getNumSamples());
    }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Grandmere"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }

    // Préréglages d'usine (liste dans PluginProcessor.cpp)
    int getNumPrograms() override;
    int getCurrentProgram() override { return programme; }
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // Câbles : modifiés depuis l'interface, sauvegardés avec le projet
    std::vector<Cable> getCables() const;
    void setCables (const std::vector<Cable>&);
    // Taille de la fenêtre, gardée dans l'état du projet
    int largeurMemorisee (int parDefaut) const;
    void memoriserLargeur (int largeur);

    juce::AudioProcessorValueTreeState apvts;

    // Réglages internes, hors paramètres (choix à l'écoute, 2026-11-30) :
    // VCA : 0 = multiplication parfaite (avant), 1 = 902 linéaire, 2 = 902 exponentiel (gm::Vca902)
    int vcaLoi = gm::Vca902::Lineaire; // choisi à l'écoute le 2026-11-30
    // Ressort : sortie en opposition de phase avec l'entrée, comme le 905 (papier de recherche, partie 905).
    // Schéma 993-042648 : sec et mouillé sont sommés par 10 k puis passent ensemble par Q4, émetteur commun
    // (inverseur) : c'est TOUTE la sortie qui est inversée, pas le mouillé seul. (Inverser le mouillé seul,
    // le 2026-11-30 au matin, creusait le fondamental et décalait la hauteur perçue d'environ −10 cents.)
    bool ressortInverse = true;
    // Scie des oscillateurs : montée en demi-cosinus et remise à zéro finie (Pekonen 2011)
    bool scieArrondie = true;
    int programme = 0;

    // Préréglages de l'utilisateur : un fichier par patch (boutons + câbles, sans les séquences ni
    // PLAY/HOLD), dans Documents\Analogue Touch\Grand-mère\Préréglages
    static juce::File dossierPrereglages();
    static constexpr const char* extensionPrereglage = ".grandmere";
    juce::Array<juce::File> mesPrereglages() const;               // triés par nom
    bool enregistrerPrereglage (const juce::File& fichier);
    bool chargerPrereglage (const juce::File& fichier);
    juce::String prereglageCourant;                               // nom du dernier chargé ou enregistré
    juce::MidiKeyboardState keyboardState;
    std::atomic<float> uiBend { 0.0f }; // molette PITCH de l'interface, -1..1
    std::atomic<int> stepFlash { 0 };    // compteur de pas, pour la diode RATE
    std::atomic<bool> hostTempo { false };
    std::atomic<float> tapBpm { 120.0f }; // tempo interne en SYNC quand l'hôte n'en donne pas

    // Boutons PLAY/HOLD/TAP (0, 1, 2) : en REC ils deviennent TIE/REST/ACCENT
    void pressButton (int which);

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

private:
    void handleMidi (const juce::MidiMessage&);
    void directOn (int note, bool othersHeld);
    void directOff();
    void renderVoice (float* dry, float* rev, int numSamples);
    void pushRouting (const std::vector<Cable>&);
    // Pose un patch complet d'un coup : chaque réglage reçoit sa valeur finale une seule fois (celle
    // donnée, sinon sa valeur par défaut), puis les câbles. PLAY et HOLD ne sont pas touchés.
    void appliquerPatch (const std::map<juce::String, double>& valeurs, const std::vector<Cable>& cables);
    void assainirParametres(); // remet à sa valeur par défaut tout réglage non fini (NaN, infini)
    // Les propriétés de l'état (câbles, largeur) sont écrites par l'interface et copiées par l'hôte pour
    // la sauvegarde, sur un autre fil : tout accès à apvts.state passe par ce verrou
    mutable juce::CriticalSection etatLock;
    float param (const char* id) const { return apvts.getRawParameterValue (id)->load(); }

    struct P; // valeurs des paramètres lues une fois par bloc
    std::unique_ptr<P> p;

    // Table de routage : pour chaque entrée, les sorties qui l'alimentent.
    // L'indice gm::NumJacks désigne le bus du multiple.
    struct Routing
    {
        static constexpr int maxSrc = 8;
        std::array<std::array<int, maxSrc>, gm::NumJacks> src {};
        std::array<int, gm::NumJacks> count {};
        std::array<int, maxSrc> multSrc {};
        int multCount = 0;
        std::array<int, gm::NumJacks> dests {}; // les entrées branchées, pour ne parcourir qu'elles
        int numDests = 0;
    };
    Routing routing, pendingRouting;
    juce::SpinLock routingLock;
    bool routingDirty = false;

    std::array<float, gm::NumJacks + 1> outs {}; // tensions des sorties, en volts
    std::array<float, gm::NumJacks> ins {};

    double hostRate = 44100.0;
    int overOrder = 2, overFactor = 4; // suréchantillonnage : ×4, ×2 ou ×1 selon la fréquence de l'hôte
    float fs = 176400.0f; // fréquence interne

    std::unique_ptr<juce::dsp::Oversampling<float>> oversampler;
    juce::AudioBuffer<float> work; // 0 : sortie VCA, 1 : entrée du ressort
    std::vector<float> wetBuf;     // sortie du ressort, un bloc

    gm::Osc osc1, osc2;
    gm::Ladder ladder;
    gm::OnePoleHP hpf, linFmBlock;
    gm::Adsr env;
    gm::Lfo lfo;
    gm::Rng noise;
    gm::Drift drift1 { 0x1234567u }, drift2 { 0x7654321u };
    gm::SpringTank spring;
    gm::Vca902 vca902;

    // Arpégiateur / séquenceur
    struct VoiceTarget : gm::ArpSeq::Target
    {
        explicit VoiceTarget (GrandmereProcessor& o) : owner (o) {}
        void stepOn (int note, bool legato) override;
        void stepOff() override { owner.gate = false; owner.gateFell = true; }
        GrandmereProcessor& owner;
    };
    gm::ArpSeq arp;
    VoiceTarget voiceTarget { *this };
    bool wasConsuming = false, retrig = false;
    double beatInc = 0.0;
    std::atomic<int> tieReq { 0 }, restReq { 0 }, accentReq { 0 };
    int tieSeen = 0, restSeen = 0, accentSeen = 0;
    std::vector<double> taps;

    // Jeu
    std::vector<int> held;
    bool gate = false, envGate = false, lfoSyncHigh = false;
    bool gateFell = false; // la porte vient de retomber, dans l'instant présent (voir directOn)
    float targetPitch = 60.0f, pitch = 60.0f;
    float velocity = 0.0f;
    float bend = 0.0f;   // -1..1
    float modCC = 0.0f;  // molette MIDI 0..1
    float kbRelease = 0.0f;

    // Lissage
    float sCutoffOct = 0.0f, sRes = 0.0f, sMix1 = 0.0f, sMix2 = 0.0f, sMixN = 0.0f, sVol = 0.0f, sRevMix = 0.0f;
    float smooth = 0.0f;

    float dcX = 0.0f, dcY = 0.0f;
    bool ressortCoupe = false; // REVERB à zéro : le ressort est vidé et ne calcule plus
    float coefOct = std::numeric_limits<float>::quiet_NaN(), coefG = 0.0f; // coefficient du filtre gardé

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GrandmereProcessor)
};
