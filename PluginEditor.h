#pragma once
#include <juce_gui_extra/juce_gui_extra.h>
#include "PluginProcessor.h"
#include "BreathMenu.h"
#include "BreathSkin.h"
#include "WindowMinSize.h"
#include "NineHandsDefaultSize.h"

class BreathEditor;

//==============================================================================
//  Breath 1.1 : interface d'après le design « Breath UI v6 » (mockup 2350 x 1800, design px)
//  fond = châssis en image (cache à la résolution de l'écran, reconstruit par le timer) ;
//  potards Knobsmith (couronne + centre + repère tournent, reflet fixe), jauges vectorielles,
//  VU RMS, LED CLIP, boutons POWER / LINK / 2X à ressort, écran « air » animé dans le grand verre.
//==============================================================================
namespace BreathUi
{
    using namespace juce;
    constexpr int kW = 705, kH = 540;            // taille par défaut, annoncée « 60 % » (100 % = 1175 x 900)
    constexpr int kMaxW = 1763, kMaxH = 1350;    // 150 %
    constexpr float kDW = 2350.0f, kDH = 1800.0f;

    namespace col
    {
        const Colour accent (0xff0095e5), accentHi (0xff00b1ff), accentDeep (0xff026c9b),
                     grey (0xff6c6e70), greyDark (0xff58595b), amber (0xffe0a526), red (0xffe5252a);
    }

    // zones (design px) du mockup
    namespace zone
    {
        const Rectangle<float> screen  { 77.0f, 242.0f, 1698.5f, 896.0f };     // grand verre noir
        const Rectangle<float> presets { 1029.5f, 54.5f, 786.0f, 71.0f };      // écran des presets (creux)
        const Rectangle<float> vu      { 1900.0f, 260.0f, 370.0f, 850.0f };    // clic = remise à zéro PEAK / CLIP
    }

    //------------------------------------------------------------------ potard (pile Knobsmith + jauge + repère)
    class Knob : public Component
    {
    public:
        Knob (BreathEditor& e, const BreathSkin::KnobGeom& g, bool bipolar, int spriteSet);
        void attach (RangedAudioParameter* p);
        void paint (Graphics&) override;
        bool hitTest (int x, int y) override;
        void mouseDown (const MouseEvent&) override;
        void mouseDrag (const MouseEvent&) override;
        void mouseUp (const MouseEvent&) override;
        void mouseDoubleClick (const MouseEvent&) override;
        void mouseWheelMove (const MouseEvent&, const MouseWheelDetails&) override;
        void tick();                              // 30 Hz : angle (sans flou de mouvement), sprites à la taille de l'écran
        void placeIn (float scale);               // bornes = zone du potard (design) x échelle
        String valueText() const;
        float value() const;                      // valeur réelle (0..100 % ou dB)
        RangedAudioParameter* param = nullptr;
        const BreathSkin::KnobGeom& geom;
    private:
        BreathEditor& ed;
        bool bipolar;
        int spriteSet;                            // 0 = MID/HIGH AIR, 1 = TRIM
        std::unique_ptr<ParameterAttachment> att;
        float norm = 0.0f, dragStart = 0.0f, shownRot = 0.0f;
        bool dragging = false;
        BreathSkin::KnobSprites sprites;          // calques réduits à la taille réelle à l'écran
        int spritePx = 0;
        float rotation() const;
    };

    //------------------------------------------------------------------ écran « air » animé (dans le grand verre)
    class Screen : public Component
    {
    public:
        explicit Screen (BreathEditor& e);
        void paint (Graphics&) override;
        void tick();
    private:
        BreathEditor& ed;
        float level = -90.0f, shownLevel = -90.0f, mid = 0.0f, high = 0.0f, mist = 0.0f, phase = 0.0f;
        float trail[10] {};
        float frac (float db) const;
    };
}

//==============================================================================
class BreathEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit BreathEditor (BreathProcessor&);
    ~BreathEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void parentHierarchyChanged() override;
    void visibilityChanged() override;

    BreathProcessor& proc;
    BreathMenu::Fonts fonts;
    BreathMenu::MenuLnf menuLnf;
    juce::Typeface::Ptr mono;
    juce::Font font (int weight, float h) const;   // 0 regular, 1 medium, 2 bold, 3 chiffres
    float sc() const { return (float) getWidth() / BreathUi::kDW; }   // design px -> px
    float glow() const { return 0.25f * (float) (juce::jlimit (0, 3, proc.glowIdx.load()) + 1); }

    void showStatus (const juce::String& s);
    void showMainMenu();
    void showParamMidiMenu (juce::RangedAudioParameter* p, const juce::String& title);
    juce::PopupMenu::Options menuAt() const;
    void askRepaint (juce::Rectangle<int> r);
    bool toggleParam (const char* id);
    juce::Rectangle<int> toPx (juce::Rectangle<float> design) const;

    BreathUi::Knob midKnob, highKnob, trimKnob;
    BreathUi::Screen screen;
    std::unique_ptr<BreathSkin::SkinButton> powerBtn, linkBtn, osBtn;

    // sprites partagés (jeu @2x, réduits à la taille de l'écran par les potards)
    juce::Image knobBig[3], knobTrim[3];
    juce::Image fit (const juce::Image& src, int w, int h) const;   // réduction de qualité (par moitiés successives)
    float paintScale = 0.0f;                            // échelle du contexte de dessin, relevée dans paint()
    juce::String osLabel() const { const int q = (int) proc.prm.quality->load(); return q <= 0 ? "OFF" : juce::String (BreathProcessor::osFactor (q)) + "X"; }
    float renderScale = 0.0f;                           // outil de captures : échelle d'écran imposée (0 = celle de l'écran)
    float deviceScale() const;

private:
    friend int main (int, char**);                       // outil de captures (tools/render)
    void timerCallback() override;
    void setScaleIndex (int idx);
    static int scaleWidth (int idx);               // largeur de la fenetre a chaque taille du menu
    void useSoftwareRenderer();
    void trackHostWindow();
    void prevNextPreset (int dir);
    void savePreset();
    void loadPreset();
    void rebuildBackground();                           // châssis à la taille de l'écran (timer seulement)
    juce::String peakText() const, rmsText() const;
    void tickMeters();

    wiga::WindowMinSize hostLock;
    nhsize::SizeKeeper sizeKeeper;
    void* lastPeer = nullptr;
    double lastRendererCheck = 0, lastPaint = 0, pendingSince = 0, lastScaleCheck = 0;
    std::unique_ptr<juce::FileChooser> chooser;

    juce::Image chassis2x, vuOverlay, ledOff, ledOn, frames;
    juce::Image ledOffFit, ledOnFit, vuFit;             // réduites à la taille réelle à l'écran (timer)
    juce::Image bg;                                     // châssis à la taille physique
    int resizeSettle = 0;
    float bgScale = 0.0f;

    juce::String status;
    double statusTime = -10.0;
    bool statusShown = false;
    juce::String shownPill;
    juce::Rectangle<float> pillPrev() const, pillNext() const;
    int hoverZone = 0, lastSerial = -1;
    std::vector<float> lastVals;

    // vu-mètres
    float rmsDb[2] { -90.0f, -90.0f }, maxPeak = -90.0f, shownRms[2] { -99.0f, -99.0f };
    double clipTime = -10.0;
    bool ledShown = false;
    juce::String shownPeak, shownRmsText;
    int lastGlow = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BreathEditor)
};
