#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include <map>

// Façade d'après la vraie machine, en pixel art, dans le style retenu pour Huit le
// 12 novembre 2026 : boutons, prises, leviers, touches, molettes et câbles dessinés pixel par pixel
// (un pixel du dessin = 2 pixels de la façade), aux teintes d'origine relevées sur photos
// (marque/teintes-grandmere.md). Toutes les inscriptions sont en Silkscreen, une police pixel
// intégrée au plugin. La disposition reste celle du manuel (page 6).

// La police pixel, chargée une fois et partagée par toutes les fenêtres ouvertes du plugin, avec
// les textes déjà rendus en pixels (à la taille native de la police : un pixel de police par pixel)
struct PolicesGrandmere
{
    PolicesGrandmere();
    juce::Typeface::Ptr silkscreen;
    std::map<juce::String, juce::Image> masques;
    std::map<juce::String, juce::Image> images;   // dessins des boutons, touches, diodes… déjà prêts
};

// Un dessin fixe, rendu une fois à l'échelle physique de la fenêtre puis simplement recopié à chaque
// rafraîchissement. Sous Windows, JUCE 8 dessine la fenêtre avec Direct2D : chaque image logicielle
// dessinée y est d'abord recopiée vers la carte graphique, et la façade en compte des centaines.
struct DessinGarde
{
    void dessiner (juce::Graphics&, int w, int h, const std::function<void (juce::Graphics&)>& peindre);
    void oublier() { image = {}; }
    juce::Image image;
    float echelle = 0.0f;
    int largeur = 0, hauteur = 0;
};

class GrandmereLook : public juce::LookAndFeel_V4
{
public:
    GrandmereLook();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float start, float end, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    juce::Font getSliderPopupFont (juce::Slider&) override;
    int getSliderPopupPlacement (juce::Slider&) override;

private:
    juce::SharedResourcePointer<PolicesGrandmere> polices;   // garde la police chargée tant que la fenêtre est ouverte
};

// Levier à trois positions (KBD TRACK, VCA MODE…), lié à un paramètre à choix
class Switch3 : public juce::Component
{
public:
    Switch3 (juce::RangedAudioParameter* param);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    juce::ParameterAttachment attachment;
    int position = 0;
};

// Calque des câbles : tirer d'une prise à l'autre, reprendre un câble par son entrée,
// double-clic sur une prise pour la débrancher
class PatchLayer : public juce::Component, private juce::Timer
{
public:
    PatchLayer (GrandmereProcessor&, std::function<juce::Point<float> (int)> jackPos);
    bool hitTest (int x, int y) override;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    void timerCallback() override;
    void changeCables (std::vector<Cable> c) { cables = std::move (c); dessinCables.oublier(); }
    int jackAt (juce::Point<float>) const;
    void drawCable (juce::Graphics&, juce::Point<float> a, juce::Point<float> b, juce::Colour) const;

    GrandmereProcessor& proc;
    std::function<juce::Point<float> (int)> jackPos;
    std::vector<Cable> cables;
    DessinGarde dessinCables;   // les câbles branchés ; seul celui qu'on tire est redessiné en direct
    int dragFrom = -1;
    juce::Point<float> dragPos;
    juce::Rectangle<int> zoneTiree; // la zone du câble qu'on tire, au dernier dessin
};

// Boutons PLAY / HOLD / TAP de la main gauche (TIE / REST / ACCENT en enregistrement)
class ArpButton : public juce::Component, private juce::Timer
{
public:
    ArpButton (GrandmereProcessor&, int which, juce::Colour, const char* litParam);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    void timerCallback() override;
    GrandmereProcessor& proc;
    int which;
    juce::Colour colour;
    std::atomic<float>* litValue = nullptr;
    bool lit = false, down = false;
};

// Diode du bouton RATE de l'ARP/SEQ : clignote à chaque pas
class StepLed : public juce::Component, private juce::Timer
{
public:
    explicit StepLed (GrandmereProcessor& p) : proc (p) { startTimerHz (40); }
    void paint (juce::Graphics&) override;

private:
    void timerCallback() override;
    GrandmereProcessor& proc;
    int seen = 0;
    float glow = 0.0f;
};

// Clavier de 32 touches dessiné en pixels
class ClavierPixel : public juce::MidiKeyboardComponent
{
public:
    using juce::MidiKeyboardComponent::MidiKeyboardComponent;
    void drawWhiteNote (int note, juce::Graphics&, juce::Rectangle<float> area, bool isDown, bool isOver,
                        juce::Colour lineColour, juce::Colour textColour) override;
    void drawBlackNote (int note, juce::Graphics&, juce::Rectangle<float> area, bool isDown, bool isOver,
                        juce::Colour noteFillColour) override;
};

class Panel : public juce::Component, private juce::Timer
{
public:
    explicit Panel (GrandmereProcessor&);
    ~Panel() override;
    void paint (juce::Graphics&) override;

    static constexpr int width = 1400, height = 842;

private:
    void peindreFond (juce::Graphics&);
    DessinGarde dessinFond;
    juce::Slider& knob (const char* id, float x, float y, const char* kind = "knob");
    void sw (const char* id, float x, float y);
    void timerCallback() override; // RATE : division en SYNC, vitesse libre sinon

    GrandmereProcessor& proc;
    juce::Slider* rateDiv = nullptr;
    juce::Slider* rateFree = nullptr;
    std::atomic<float>* arpSync = nullptr;
    std::vector<std::unique_ptr<juce::Component>> widgets;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> sliderAtts;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> buttonAtts;
    juce::Slider pitchWheel;
    ClavierPixel keyboard;
    PatchLayer patch;
};

class GrandmereEditor : public juce::AudioProcessorEditor
{
public:
    explicit GrandmereEditor (GrandmereProcessor&);
    ~GrandmereEditor() override;
    void resized() override;

private:
    GrandmereProcessor& proc;
    GrandmereLook look;
    Panel panel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GrandmereEditor)
};
