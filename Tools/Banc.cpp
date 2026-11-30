// Banc de mesure : charge un VST3, l'alimente avec des signaux de test et enregistre
// entrée et sortie, pour mesurer filtres, saturation et oscillateurs hors DAW.
//
// Usage :
//   GrandmereBanc params <plugin.vst3>                  liste les paramètres
//   GrandmereBanc run <plugin.vst3> <script> <dossier>  exécute un script de mesure
//   GrandmereBanc edit <plugin.vst3> <état>             ouvre l'interface, enregistre l'état à la fermeture
//
// « state <fichier> » dans un script recharge un état enregistré ainsi.
// Script, une commande par ligne (# pour commenter) :
//   set <nom du paramètre> = <valeur 0..1>      valeur normalisée
//   settext <nom du paramètre> = <texte>        valeur telle qu'affichée (« 1000 Hz »)
//   show <nom du paramètre>                     affiche la valeur courante
//   noteon <note> <vélocité> / noteoff <note>   au début du prochain rendu
//   input silence | noise <dBFS> | sine <Hz> <dBFS> | impulse <dBFS>
//   pump <ms>                                   laisse tourner la boucle de messages
//   reset                                       remet le plugin à zéro
//   render <secondes> <nom>                     écrit <nom>.f32 (sortie G, sortie D, entrée)
//
// Les fichiers .f32 sont des flottants 32 bits entrelacés, 3 voies, à 48 kHz.

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_events/juce_events.h>
#include <cmath>
#include <cstdio>

namespace
{
constexpr double rate = 48000.0;
constexpr int block = 256;

struct FixedPlayHead : juce::AudioPlayHead
{
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setBpm (120.0);
        info.setTimeSignature (juce::AudioPlayHead::TimeSignature {});
        info.setIsPlaying (false);
        return info;
    }
};

std::unique_ptr<juce::AudioPluginInstance> load (const juce::String& path)
{
    juce::VST3PluginFormat vst3;
    juce::OwnedArray<juce::PluginDescription> descs;
    vst3.findAllTypesForFile (descs, path);
    if (descs.isEmpty())
    {
        std::printf ("Aucun plugin trouvé dans %s\n", path.toRawUTF8());
        return nullptr;
    }
    juce::String err;
    auto inst = vst3.createInstanceFromDescription (*descs[0], rate, block, err);
    if (inst == nullptr)
    {
        std::printf ("Échec du chargement : %s\n", err.toRawUTF8());
        return nullptr;
    }
    inst->enableAllBuses();
    inst->setRateAndBufferSizeDetails (rate, block);
    inst->prepareToPlay (rate, block);
    std::printf ("Chargé : %s (%s), %d entrées, %d sorties\n", descs[0]->name.toRawUTF8(),
                 descs[0]->manufacturerName.toRawUTF8(), inst->getTotalNumInputChannels(), inst->getTotalNumOutputChannels());
    return inst;
}

juce::AudioProcessorParameter* findParam (juce::AudioPluginInstance& p, const juce::String& name)
{
    for (auto* param : p.getParameters())
        if (param->getName (256).trim().equalsIgnoreCase (name.trim()))
            return param;
    return nullptr;
}

void pump (int ms)
{
    juce::MessageManager::getInstance()->runDispatchLoopUntil (ms);
}

struct Source
{
    enum Kind { Silence, Noise, Sine, Impulse } kind = Silence;
    float gain = 0.0f;
    double freq = 0.0, phase = 0.0;
    juce::Random rng { 1234 };
    bool fired = false;

    float next()
    {
        switch (kind)
        {
            case Noise: return gain * (rng.nextFloat() * 2.0f - 1.0f) * 1.7320508f; // bruit blanc, valeur efficace = gain
            case Sine:
            {
                const float s = gain * (float) std::sin (phase);
                phase += juce::MathConstants<double>::twoPi * freq / rate;
                if (phase > juce::MathConstants<double>::twoPi) phase -= juce::MathConstants<double>::twoPi;
                return s;
            }
            case Impulse: if (fired) return 0.0f; fired = true; return gain;
            case Silence: break;
        }
        return 0.0f;
    }
};

int listParams (const juce::String& path)
{
    auto inst = load (path);
    if (inst == nullptr) return 1;
    pump (500);
    int i = 0;
    for (auto* param : inst->getParameters())
    {
        std::printf ("%4d  %-40s  %.4f  [%s]  pas=%d\n", i++, param->getName (256).toRawUTF8(), param->getValue(),
                     param->getCurrentValueAsText().toRawUTF8(), param->getNumSteps());
    }
    return 0;
}

// Ouvre l'interface du plugin ; à la fermeture de la fenêtre, son état est enregistré
// dans le fichier (pour patcher un plugin modulaire puis le mesurer avec « state » dans un script).
int editState (const juce::String& path, const juce::File& stateFile)
{
    auto inst = load (path);
    if (inst == nullptr) return 1;
    if (stateFile.existsAsFile())
    {
        juce::MemoryBlock mb;
        stateFile.loadFileAsData (mb);
        inst->setStateInformation (mb.getData(), (int) mb.getSize());
    }

    struct Window : juce::DocumentWindow
    {
        Window() : DocumentWindow ("Banc - fermer la fenetre pour enregistrer", juce::Colours::black, closeButton) {}
        void closeButtonPressed() override { juce::MessageManager::getInstance()->stopDispatchLoop(); }
    };
    {
        Window w;
        w.setUsingNativeTitleBar (true);
        w.setContentOwned (inst->createEditorIfNeeded(), true);
        w.setResizable (true, false);
        w.centreWithSize (w.getWidth(), w.getHeight());
        w.setVisible (true);
        juce::MessageManager::getInstance()->runDispatchLoop();
        w.clearContentComponent();
    }

    juce::MemoryBlock mb;
    inst->getStateInformation (mb);
    stateFile.replaceWithData (mb.getData(), mb.getSize());
    std::printf ("État enregistré : %s (%d octets)\n", stateFile.getFullPathName().toRawUTF8(), (int) mb.getSize());
    return 0;
}

int runScript (const juce::String& path, const juce::File& script, const juce::File& dir)
{
    auto inst = load (path);
    if (inst == nullptr) return 1;
    dir.createDirectory();
    FixedPlayHead head;
    inst->setPlayHead (&head);
    pump (500);

    Source src;
    juce::MidiBuffer pendingMidi;
    const int chans = std::max (inst->getTotalNumInputChannels(), inst->getTotalNumOutputChannels());
    juce::AudioBuffer<float> buf (std::max (2, chans), block);

    juce::StringArray lines;
    script.readLines (lines);
    int lineNo = 0;
    for (auto raw : lines)
    {
        ++lineNo;
        auto line = raw.upToFirstOccurrenceOf ("#", false, false).trim();
        if (line.isEmpty()) continue;
        const auto cmd = line.upToFirstOccurrenceOf (" ", false, false);
        const auto rest = line.fromFirstOccurrenceOf (" ", false, false).trim();
        auto tokens = juce::StringArray::fromTokens (rest, " ", "");

        if (cmd == "set" || cmd == "settext")
        {
            const auto name = rest.upToFirstOccurrenceOf ("=", false, false);
            const auto value = rest.fromFirstOccurrenceOf ("=", false, false).trim();
            auto* param = findParam (*inst, name);
            if (param == nullptr) { std::printf ("ligne %d : paramètre introuvable « %s »\n", lineNo, name.trim().toRawUTF8()); return 1; }
            const float v = cmd == "set" ? value.getFloatValue() : param->getValueForText (value);
            param->beginChangeGesture();
            param->setValueNotifyingHost (v);
            param->endChangeGesture();
        }
        else if (cmd == "show")
        {
            if (auto* param = findParam (*inst, rest))
                std::printf ("%s = %.4f [%s]\n", rest.toRawUTF8(), param->getValue(), param->getCurrentValueAsText().toRawUTF8());
        }
        else if (cmd == "noteon")
            pendingMidi.addEvent (juce::MidiMessage::noteOn (1, tokens[0].getIntValue(), (juce::uint8) tokens[1].getIntValue()), 0);
        else if (cmd == "noteoff")
            pendingMidi.addEvent (juce::MidiMessage::noteOff (1, tokens[0].getIntValue()), 0);
        else if (cmd == "input")
        {
            src = Source();
            const auto kind = tokens[0];
            if (kind == "noise") { src.kind = Source::Noise; src.gain = juce::Decibels::decibelsToGain (tokens[1].getFloatValue()); }
            else if (kind == "sine") { src.kind = Source::Sine; src.freq = tokens[1].getDoubleValue(); src.gain = juce::Decibels::decibelsToGain (tokens[2].getFloatValue()); }
            else if (kind == "impulse") { src.kind = Source::Impulse; src.gain = juce::Decibels::decibelsToGain (tokens[1].getFloatValue()); }
        }
        else if (cmd == "state")
        {
            juce::MemoryBlock mb;
            if (! juce::File (rest.unquoted()).loadFileAsData (mb)) { std::printf ("ligne %d : état illisible\n", lineNo); return 1; }
            inst->setStateInformation (mb.getData(), (int) mb.getSize());
        }
        else if (cmd == "pump")
            pump (tokens[0].getIntValue());
        else if (cmd == "reset")
            inst->reset();
        else if (cmd == "render")
        {
            const int total = (int) (tokens[0].getDoubleValue() * rate);
            const bool takesInput = inst->getTotalNumInputChannels() > 0;
            std::vector<float> out ((size_t) total * 3);
            int bad = 0;
            for (int start = 0; start < total; start += block)
            {
                const int n = std::min (block, total - start);
                buf.setSize (buf.getNumChannels(), n, false, false, true);
                buf.clear();
                for (int i = 0; i < n; ++i)
                {
                    const float s = src.next();
                    out[(size_t) (start + i) * 3 + 2] = s;
                    if (takesInput)
                        for (int ch = 0; ch < inst->getTotalNumInputChannels(); ++ch)
                            buf.setSample (ch, i, s);
                }
                juce::MidiBuffer midi;
                if (start == 0) midi.swapWith (pendingMidi);
                inst->processBlock (buf, midi);
                const int outs = inst->getTotalNumOutputChannels();
                for (int i = 0; i < n; ++i)
                    for (int ch = 0; ch < 2; ++ch)
                    {
                        const float s = buf.getSample (std::min (ch, outs - 1), i);
                        if (! std::isfinite (s)) ++bad;
                        out[(size_t) (start + i) * 3 + (size_t) ch] = s;
                    }
            }
            auto file = dir.getChildFile (tokens[1] + ".f32");
            file.deleteFile();
            juce::FileOutputStream os (file);
            os.write (out.data(), out.size() * sizeof (float));
            float peak = 0.0f;
            for (size_t i = 0; i < out.size(); i += 3) peak = std::max (peak, std::abs (out[i]));
            std::printf ("%-24s pic %6.1f dBFS  NaN %d\n", tokens[1].toRawUTF8(), juce::Decibels::gainToDecibels (peak, -150.0f), bad);
        }
        else
        {
            std::printf ("ligne %d : commande inconnue « %s »\n", lineNo, cmd.toRawUTF8());
            return 1;
        }
    }
    inst->releaseResources();
    return 0;
}
} // namespace

int main (int argc, char** argv)
{
    std::setvbuf (stdout, nullptr, _IONBF, 0); // messages visibles même si le plugin plante
    juce::ScopedJuceInitialiser_GUI init;
    if (argc >= 3 && juce::String (argv[1]) == "params")
        return listParams (argv[2]);
    if (argc >= 5 && juce::String (argv[1]) == "run")
        return runScript (argv[2], juce::File (juce::String (argv[3])), juce::File (juce::String (argv[4])));
    if (argc >= 4 && juce::String (argv[1]) == "edit")
        return editState (argv[2], juce::File (juce::String (argv[3])));
    std::printf ("Usage : GrandmereBanc params <plugin.vst3> | run <plugin.vst3> <script> <dossier>"
                 " | edit <plugin.vst3> <fichier d'état>\n");
    return 2;
}
