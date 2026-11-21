#pragma once
#include <juce_gui_extra/juce_gui_extra.h>
#include "PluginProcessor.h"
#include "BreathMenu.h"
#include "WindowMinSize.h"

class BreathEditor;

namespace BreathUi
{
    using namespace juce;
    constexpr int kW = 780, kH = 540;            // taille par défaut, annoncée « 60 % »
    constexpr int kMaxW = 1950, kMaxH = 1350;    // 150 % (100 % = 1300 x 900)

    // façade blanche, lumière en haut à gauche (45°), accent bleu ciel « air »
    namespace col
    {
        const Colour face (0xffeceff2), faceLit (0xfff8f9fb), faceShade (0xffd6dbe1), plate (0xfff3f5f7),
                     ink (0xff262c34), text (0xff3a424c), dim (0xff7d8894), faint (0xffaab3bd),
                     accent (0xff2f9be8), accentHi (0xff7cc8ff), accentDeep (0xff1b6fb0),
                     well (0xffdde2e7), groove (0xffc9d0d7), amber (0xffe0a526), red (0xffe5484d);
    }

    //------------------------------------------------------------------ potard en verre dépoli
    // disque translucide, point lumineux bleu qui diffuse dans le verre (tourne, flou de mouvement selon la vitesse) ;
    // reflets et ombre fixes (lumière en haut à gauche) ; anneau de valeur lumineux dans sa gorge
    class Knob : public Component
    {
    public:
        Knob (BreathEditor& e, String labelText);
        void attach (RangedAudioParameter* p);
        void paint (Graphics&) override;
        void mouseDown (const MouseEvent&) override;
        void mouseDrag (const MouseEvent&) override;
        void mouseUp (const MouseEvent&) override;
        void mouseDoubleClick (const MouseEvent&) override;
        void mouseWheelMove (const MouseEvent&, const MouseWheelDetails&) override;
        void tick();                              // 30 Hz : flou de mouvement, souffle
        // géométrie (coordonnées du potard)
        Point<float> centre() const;
        float ringRadius() const;                 // anneau de valeur
        float capRadius() const;                  // jupe du potard
        float breathRadius() const;               // anneau « souffle » (air ajouté en ce moment)
        float u() const;                          // unité de dessin du potard (suit sa taille)
        String valueText() const;
        bool bipolar() const;
        float angleOf (float v) const;
        float activity = 0.0f;
        bool showActivity = false;
        RangedAudioParameter* param = nullptr;
        String label;
        std::function<String (float)> format;
    private:
        BreathEditor& ed;
        std::unique_ptr<ParameterAttachment> att;
        float norm = 0.0f, dragStart = 0.0f, shownAngle = 0.0f, prevAngle = 0.0f, blur = 0.0f, blurDir = 1.0f, shownAct = 0.0f;
        bool dragging = false;
    };

    //------------------------------------------------------------------ écran « air » animé
    // arc de points : niveau des aigus en direct (comète lumineuse), deux arcs intérieurs : air ajouté (MID / HIGH),
    // brume bleue qui « respire » avec l'air ajouté ; verre sombre en creux, reflet fixe (lumière en haut à gauche)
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

    //------------------------------------------------------------------ vumètre de sortie : crête (trait) + RMS (barre)
    class Meter : public Component
    {
    public:
        explicit Meter (BreathEditor& e);
        void paint (Graphics&) override;
        void mouseDown (const MouseEvent&) override;
        void tick();
        Rectangle<float> barsArea() const;
    private:
        BreathEditor& ed;
        float peak[2] { -90, -90 }, rms[2] { -90, -90 }, hold[2] { -90, -90 }, maxPeak = -90;
        double holdT[2] {};
        float clipGlow = 0.0f;
        float yOf (float db, Rectangle<float> r) const;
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
    void parentHierarchyChanged() override;
    void visibilityChanged() override;

    BreathProcessor& proc;
    BreathMenu::Fonts fonts;
    BreathMenu::MenuLnf menuLnf;
    juce::Typeface::Ptr mono;
    juce::Font font (int weight, float h) const;   // 0 regular, 1 medium, 2 bold, 3 chiffres
    float sc() const { return (float) getWidth() / (float) BreathUi::kW; }
    float glow() const { return 0.25f * (float) (juce::jlimit (0, 3, proc.glowIdx.load()) + 1); }

    void showStatus (const juce::String& s);
    void showMainMenu();
    void showParamMidiMenu (juce::RangedAudioParameter* p, const juce::String& title);
    juce::PopupMenu::Options menuAt() const;
    void askRepaint (juce::Rectangle<int> r);
    bool toggleParam (const char* id);

    BreathUi::Meter meter;
    BreathUi::Screen screen;
    BreathUi::Knob midKnob, highKnob, trimKnob;

private:
    friend int main (int, char**);                       // outil de captures (tools/render)
    void timerCallback() override;
    void setScaleIndex (int idx);
    void useSoftwareRenderer();
    void trackHostWindow();
    void prevNextPreset (int dir);
    void savePreset();
    void loadPreset();
    void rebuildBackground();                           // façade + ombres + occlusion (timer seulement)
    void paintStatic (juce::Graphics& g);
    void paintKnobCaption (juce::Graphics& g, const BreathUi::Knob& k);

    std::unique_ptr<juce::Drawable> logo;
    wiga::WindowMinSize hostLock;
    void* lastPeer = nullptr;
    double lastRendererCheck = 0, lastPaint = 0, pendingSince = 0, lastScaleCheck = 0;
    std::unique_ptr<juce::FileChooser> chooser;

    juce::Image bg;                                     // fond précalculé à la résolution physique
    int resizeSettle = 0;
    float bgScale = 0.0f;
    juce::Rectangle<int> bgBounds;

    juce::String status, lastStatusDrawn;
    double statusTime = -10.0;
    float statusAlpha = 0.0f;
    juce::Rectangle<float> pill() const, pillPrev() const, pillNext() const, powerRect() const, linkRect() const;
    int hoverZone = 0;
    std::vector<float> lastVals;
    float powerGlow = 1.0f, linkGlow = 0.0f;
    int lastGlow = -1, lastLatency = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BreathEditor)
};
