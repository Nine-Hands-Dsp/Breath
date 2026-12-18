// BreathSkin.h — dessin de la nouvelle interface Breath (mockup 2350 x 1800).
// Fourni avec le paquet d'interface v6 (déc. 2026) ; adapté pour Breath 1.1.0 : clic droit (MIDI) et libellé texte des boutons.
// Header seul, JUCE 8. Toutes les coordonnées sont en "design px" (voir spec/breath_ui_spec.json).
// Usage : dans paint(), faire  g.addTransform (AffineTransform::scale (BreathSkin::scaleFor (*this)));
//         puis dessiner avec les coordonnées design ci-dessous.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <cmath>
#include <functional>
#include <utility>
#include <vector>

namespace BreathSkin
{
using namespace juce;

//==================================================================== constantes
constexpr float kDesignW = 2350.0f, kDesignH = 1800.0f;
inline float scaleFor (const Component& c) noexcept { return (float) c.getWidth() / kDesignW; }

namespace Col
{
    const Colour blue       { 0xff0095e5 };   // bleu actif (boutons, textes %, milieu des dégradés)
    const Colour grey       { 0xff6c6e70 };   // gris inactif
    const Colour red        { 0xffe5252a };   // valeurs PEAK / RMS
    const Colour gaugeDark  { 0xff026c9b };
    const Colour gaugeLight { 0xff00b1ff };
    const Colour indicator  { 0xff089ded };   // anneau repère des potards (comme knob.png)
}

// Angles JUCE : radians, 0 = 12 h, sens horaire.  7 h 30 -> 4 h 30 = 270 degres.
constexpr float kStartRad = 5.0f * MathConstants<float>::pi / 4.0f;
constexpr float kSweepRad = 3.0f * MathConstants<float>::pi / 2.0f;

struct KnobGeom
{
    Point<float> centre; float zoneR, bodySize, gaugeR, stroke, indDist, indOuter, indHole;
};
// bodySize = 2 x zoneR : les calques 800x800 du potard (Knobsmith) occupent exactement le cercle bleu 1769A0.
inline const KnobGeom kMidAir  { { 572.5f, 1368.0f },  170.0f, 340.0f, 144.5f, 12.0f, 116.03f, 11.77f, 5.65f };
inline const KnobGeom kHighAir { { 1280.0f, 1368.0f }, 170.0f, 340.0f, 144.5f, 12.0f, 116.03f, 11.77f, 5.65f };
inline const KnobGeom kTrim    { { 2083.75f, 1283.0f },  85.0f, 170.0f,  72.25f, 6.0f, 58.01f, 5.89f, 2.83f };

//==================================================================== échelle / texte
// Choix du jeu d'images : @2x si la taille écran dépasse la taille @1x (design 2350 px)
inline bool useHiResSprites (const Component& c) noexcept
{
    const float device = (float) Desktop::getInstance().getDisplays().getDisplayForRect (c.getScreenBounds())->scale;
    return scaleFor (c) * device > 1.0f;
}

// Texte centré sur l'ENCRE (pas sur la boîte) avec crénage (tracking) en px design.
// sizePx = corps en px design (em).  baselineY = ligne de base en px design.
inline void drawInkCentredText (Graphics& g, const String& text, const Font& baseFont, float sizePx,
                                float trackingPx, float centreX, float baselineY, Colour colour)
{
    const Font f = baseFont.withPointHeight (sizePx);       // withPointHeight = corps (em) en px, pas ascent+descent
    GlyphArrangement ga;
    ga.addLineOfText (f, text, 0.0f, 0.0f);
    for (int i = 1; i < ga.getNumGlyphs(); ++i)
        ga.moveRangeOfGlyphs (i, 1, trackingPx * (float) i, 0.0f);
    Path p; ga.createPath (p);
    const auto b = p.getBounds();
    p.applyTransform (AffineTransform::translation (centreX - b.getCentreX(), baselineY));
    g.setColour (colour);
    g.fillPath (p);
}

// Variante centrée en X ET en Y sur l'encre (libellé du bouton 2X).
inline void drawInkCentredBoth (Graphics& g, const String& text, const Font& baseFont, float sizePx,
                                float trackingPx, Point<float> centre, Colour colour)
{
    const Font f = baseFont.withPointHeight (sizePx);
    GlyphArrangement ga; ga.addLineOfText (f, text, 0.0f, 0.0f);
    for (int i = 1; i < ga.getNumGlyphs(); ++i) ga.moveRangeOfGlyphs (i, 1, trackingPx * (float) i, 0.0f);
    Path p; ga.createPath (p);
    const auto b = p.getBounds();
    p.applyTransform (AffineTransform::translation (centre.x - b.getCentreX(), centre.y - b.getCentreY()));
    g.setColour (colour); g.fillPath (p);
}

//==================================================================== jauges des potards
// Couleur des jauges : dégradé calculé LE LONG DE LA COURBE, en fonction de la valeur sur l'échelle complète (pas du chemin parcouru).
//   AIR  : f = valeur01       0 -> 026C9B    0,5 -> 0095E5    1 -> 00B1FF
//   TRIM : f = |dB| / 12      neutre 026C9B   +-6 dB 0095E5    +-12 dB 00B1FF   (symétrique, 026C9B au neutre)
// L'arc visible n'affiche que le début de la rampe : sa pointe a toujours la couleur exacte du niveau, et le rond repère la même.
inline Colour gaugeRamp (float f)
{
    f = jlimit (0.0f, 1.0f, f);
    return f < 0.5f ? Col::gaugeDark.interpolatedWith (Col::blue, f * 2.0f)
                    : Col::blue.interpolatedWith (Col::gaugeLight, (f - 0.5f) * 2.0f);
}
inline Colour airIndicatorColour (const KnobGeom&, float value01) { return gaugeRamp (value01); }
inline Colour trimIndicatorColour (float valueDb)                  { return gaugeRamp (std::abs (valueDb) / 12.0f); }

// Arc à couleur variable : segments de 1,5 deg (bouts droits) qui se recouvrent de 0,1 deg, + un disque à chaque extrémité (bouts ronds).
// colourAt reçoit l'angle JUCE absolu du milieu du segment. JUCE n'a pas de dégradé conique : pour économiser (3 jauges x <= 180 traits
// par image), dessiner dans un Image mis en cache et ne le régénérer que quand la valeur change.
inline void strokeRampArc (Graphics& g, Point<float> c, float r, float w, float fromRad, float toRad,
                           const std::function<Colour (float)>& colourAt)
{
    constexpr float step = 1.5f * MathConstants<float>::pi / 180.0f, over = 0.1f * MathConstants<float>::pi / 180.0f;
    for (float a = fromRad; a < toRad - 1.0e-6f; a += step)
    {
        const float b = jmin (a + step, toRad);
        Path seg;
        seg.addCentredArc (c.x, c.y, r, r, 0.0f, a > fromRad ? a - over : a, b < toRad ? b + over : b, true);
        g.setColour (colourAt (0.5f * (a + b)));
        g.strokePath (seg, PathStrokeType (w, PathStrokeType::curved, PathStrokeType::butt));
    }
    for (const float a : { fromRad, toRad })
    {
        g.setColour (colourAt (a));
        g.fillEllipse (c.x + r * std::sin (a) - w * 0.5f, c.y - r * std::cos (a) - w * 0.5f, w, w);
    }
}

// Jauge MID/HIGH AIR : arc de 7 h 30 jusqu'à la valeur (0..1). Valeur 0 : rond plein de 12 px, 026C9B (comme le repère).
inline void drawAirGauge (Graphics& g, const KnobGeom& k, float value01)
{
    value01 = jlimit (0.0f, 1.0f, value01);
    if (value01 <= 0.0f)
    {
        g.setColour (gaugeRamp (0.0f));
        g.fillEllipse (k.centre.x + k.gaugeR * std::sin (kStartRad) - k.stroke * 0.5f, k.centre.y - k.gaugeR * std::cos (kStartRad) - k.stroke * 0.5f, k.stroke, k.stroke);
        return;
    }
    strokeRampArc (g, k.centre, k.gaugeR, k.stroke, kStartRad, kStartRad + kSweepRad * value01,
                   [] (float a) { return gaugeRamp ((a - kStartRad) / kSweepRad); });
}

// Jauge TRIM : bipolaire, neutre à 12 h, valeur en dB (-12..+12). Neutre : rond de 6 px en 026C9B (2083,75 ; 1210,75).
inline void drawTrimGauge (Graphics& g, float valueDb)
{
    const auto& k = kTrim;
    const float top = kStartRad + kSweepRad * 0.5f;
    const float end = top + (kSweepRad * 0.5f) * jlimit (-1.0f, 1.0f, valueDb / 12.0f);
    if (std::abs (end - top) < 1.0e-4f)
    {
        g.setColour (gaugeRamp (0.0f));
        g.fillEllipse (k.centre.x - k.stroke * 0.5f, k.centre.y - k.gaugeR - k.stroke * 0.5f, k.stroke, k.stroke);
        return;
    }
    strokeRampArc (g, k.centre, k.gaugeR, k.stroke, jmin (top, end), jmax (top, end),
                   [top] (float a) { return gaugeRamp (std::abs (a - top) / (kSweepRad * 0.5f)); });
}

// ---- Potard Knobsmith : pile de 4 calques 800x800 (règles : third_party/Knobsmith/REGLES_INTEGRATION.txt)
//   couronne (TOURNE) -> centre (TOURNE) -> reflet (FIXE, éclairage monde) -> rond repère (vectoriel, TOURNE)
// Pivot = centre exact ; angle 0 = 12 h ; sens horaire ; plage -135..+135 deg ; ne jamais faire tourner le reflet.
struct KnobSprites { Image couronne, centre, reflet; };   // l'indicateur est un rond vectoriel (couleur = dégradé de la jauge)

// angle de rotation du potard (radians) : valeur 0..1 (AIR)  /  dB -12..+12 (TRIM)
inline float airRotation (float value01)  { return kSweepRad * (jlimit (0.0f, 1.0f, value01) - 0.5f); }
inline float trimRotation (float valueDb) { return kSweepRad * 0.5f * jlimit (-1.0f, 1.0f, valueDb / 12.0f); }

// Les images doivent être prédimensionnées à k.bodySize (x1 ou x2) : on ne rééchantillonne que les calques tournants.
inline void drawKnob (Graphics& g, const KnobGeom& k, const KnobSprites& sp, float rotationRad, Colour indicatorColour)
{
    const auto rot = AffineTransform::rotation (rotationRad, k.centre.x, k.centre.y);
    g.setImageResamplingQuality (Graphics::highResamplingQuality);
    auto place = [&] (const Image& img, bool rotates)
    {
        auto t = AffineTransform::scale (k.bodySize / (float) img.getWidth(), k.bodySize / (float) img.getHeight())
                     .translated (k.centre.x - k.bodySize * 0.5f, k.centre.y - k.bodySize * 0.5f);
        g.drawImageTransformed (img, rotates ? t.followedBy (rot) : t, false);
    };
    place (sp.couronne, true);
    place (sp.centre, true);
    place (sp.reflet, false);        // FIXE : jamais de rotation
    // rond repère : même géométrie que le calque Knobsmith d'origine, couleur = dégradé de la jauge à l'extrémité de l'arc
    const Point<float> pc (k.centre.x, k.centre.y - k.indDist);
    const float d = k.indOuter + k.indHole;
    Path ring; ring.addEllipse (pc.x - d * 0.5f, pc.y - d * 0.5f, d, d);
    ring.applyTransform (rot);
    g.setColour (indicatorColour);
    g.strokePath (ring, PathStrokeType (k.indOuter - k.indHole));
}

//==================================================================== VU
inline float dbToY (float db) noexcept
{
    static constexpr float D[8] = { 0.f, -6.f, -12.f, -18.f, -24.f, -36.f, -48.f, -60.f };
    static constexpr float Y[8] = { 305.f, 424.98f, 538.07f, 641.47f, 736.83f, 900.3f, 1019.88f, 1075.f };
    if (db >= D[0]) return 304.0f;
    if (db <= D[7]) return 1076.0f;
    for (int i = 0; i < 7; ++i)
        if (db <= D[i] && db >= D[i + 1])
            return jmap (db, D[i], D[i + 1], Y[i], Y[i + 1]);
    return 1076.0f;
}

inline ColourGradient vuGradient()
{
    ColourGradient gr (Colour (0xff026c9b), 0.0f, 1076.0f, Colour (0xffe5252a), 0.0f, 304.0f, false);
    static const std::pair<double, uint32> st[] = {
        { .5, 0xff0095e5 }, { .85, 0xff00b1ff }, { .91, 0xff01affd }, { .93, 0xff08abf6 }, { .94, 0xff14a4eb },
        { .95, 0xff259adc }, { .96, 0xff3b8cc7 }, { .97, 0xff567cae }, { .98, 0xff776890 }, { .99, 0xff9c516d }, { 1.0, 0xffc53846 } };
    for (auto& s : st) gr.addColour (s.first, Colour (s.second));
    return gr;                                         // dernier stop (offset 1) = e5252a = couleur de fin
}

// barX = 1936.5 (L) ou 2197 (R).  overlayOrigin = {1930,298} (L) ou {2190.5,298} (R). overlay = vu_slot_overlay.
inline void drawVuBar (Graphics& g, float barX, Point<float> overlayOrigin, const Image& overlay, float rmsDb)
{
    const float y = dbToY (rmsDb);
    if (y >= 1076.0f) return;                          // rien à dessiner sous -60 dB
    Path clip;    clip.addRoundedRectangle (barX, 304.0f, 34.0f, 772.0f, 5.85f);
    Path aboveY;  aboveY.addRectangle (barX - 1.0f, y, 40.0f, 1100.0f - y);
    g.saveState();
    g.reduceClipRegion (clip);                          // arrondis de la barre
    g.reduceClipRegion (aboveY);                        // le "masque" : tout ce qui est au-dessus du niveau est coupé
    g.setGradientFill (vuGradient());
    g.fillRect (Rectangle<float> (barX - 1.0f, y, 40.0f, 1100.0f - y));
    g.drawImage (overlay, Rectangle<float> (overlayOrigin.x, overlayOrigin.y, 46.0f, 784.0f));   // ombre interne sur la partie remplie
    g.restoreState();
}

//==================================================================== LED
// center {2083.75, 382}. Le disque noir (r=16.5) et l'anneau de découpe sont déjà dans le chassis.
inline void drawLed (Graphics& g, const Image& sprite, bool on, const Image& spriteOn)
{
    Path clip; clip.addEllipse (2083.75f - 15.0f, 382.0f - 15.0f, 30.0f, 30.0f);
    g.saveState();
    g.reduceClipRegion (clip);
    g.drawImage (on ? spriteOn : sprite, Rectangle<float> (2083.75f - 15.6f, 382.0f - 15.6f, 31.2f, 31.2f));
    g.restoreState();
}

//==================================================================== boutons : ressort + frames
struct PressSpring
{
    float p = 0.0f, v = 0.0f;                          // p : 0 = relâché, 1 = enfoncé
    static constexpr float k = 520.0f, c = 36.0f;
    void step (float target, float dtSeconds) noexcept
    {
        const float dt = jmin (dtSeconds, 1.0f / 30.0f);
        v += (k * (target - p) - c * v) * dt;
        p += v * dt;
    }
    bool settled (float target) const noexcept { return std::abs (p - target) < 0.002f && std::abs (v) < 0.01f; }
};

// Bouton à bascule : 3 instances (POWER, LINK, 2X). Dessine en coordonnées design autour de son centre.
class SkinButton : public Component, private Timer
{
public:
    // frames : button_frames_{1x,2x}.png (9 images de 180x115 px design côte à côte)
    // icon   : Drawable issu de icon_*.svg (noir pur #000 : remplacé par la couleur d'état)
    SkinButton (Image framesSheet, std::unique_ptr<Drawable> iconDrawable, Point<float> centreDesign)
        : frames (std::move (framesSheet)), icon (std::move (iconDrawable)), centre (centreDesign) {}

    std::function<void (bool)> onToggle;               // appelé au relâchement dans la zone
    std::function<void()> onRightClick;                // clic droit : menu MIDI (NINE HANDS)
    String label;                                      // libellé texte à la place de l'icône (bouton 2X)
    Typeface::Ptr labelFace;
    void setState (bool on, bool animate = true)
    {
        if (on == state && (animate || std::abs (colourMix - (on ? 1.0f : 0.0f)) < 1.0e-6f)) return;
        state = on; if (! animate) { colourMix = on ? 1.0f : 0.0f; repaint(); return; }
        startTimerHz (60);
    }
    bool getState() const noexcept { return state; }
    void setFrameScale (float framePixelsPerDesignPx) { frameScale = framePixelsPerDesignPx; }   // 1 pour @1x, 2 pour @2x
    // images des 9 positions déjà réduites à la taille réelle à l'écran (sinon la réduction x5 à l'affichage
    // crénelle le tour du bouton) ; construites par le timer de l'éditeur
    void setFrameCache (std::vector<Image> c) { cache = std::move (c); repaint(); }

    // Le composant couvre la zone 180 x 115 design px centrée sur le bouton (setBounds en px réels = x scale).
    void paint (Graphics& g) override
    {
        const float s = (float) getWidth() / 180.0f;
        g.addTransform (AffineTransform::scale (s).translated ((float) getWidth() * 0.5f, (float) getHeight() * 0.5f));
        drawLocal (g);                                  // repère local : design px, origine = centre du bouton
    }

    void drawLocal (Graphics& g) const
    {
        constexpr int FW = 180, FH = 115, N = 9;
        const float pr = jlimit (0.0f, 1.0f, spring.p) * (float) (N - 1);
        const int i0 = (int) std::floor (pr), i1 = jmin (N - 1, i0 + 1);
        const float f = pr - (float) i0;
        g.setImageResamplingQuality (Graphics::highResamplingQuality);
        const auto src = [&] (int i) { return Rectangle<int> (i * FW * (int) frameScale, 0, FW * (int) frameScale, FH * (int) frameScale); };
        const Rectangle<float> dst (-90.0f, -57.5f, (float) FW, (float) FH);
        g.setOpacity (1.0f);
        if ((int) cache.size() == N)
        {
            g.drawImage (cache[(size_t) i0], dst);
            if (f > 0.001f) { g.setOpacity (f); g.drawImage (cache[(size_t) i1], dst); g.setOpacity (1.0f); }
        }
        else
        {
        g.drawImage (frames, dst.getX(), dst.getY(), dst.getWidth(), dst.getHeight(), src (i0).getX(), 0, src (i0).getWidth(), src (i0).getHeight());
        if (f > 0.001f)
        {
            g.setOpacity (f);
            g.drawImage (frames, dst.getX(), dst.getY(), dst.getWidth(), dst.getHeight(), src (i1).getX(), 0, src (i1).getWidth(), src (i1).getHeight());
            g.setOpacity (1.0f);
        }
        }
        if (label.isNotEmpty() && labelFace != nullptr)
        {
            const float sc = 1.0f - (1.0f - 0.985f) * jlimit (0.0f, 1.0f, spring.p);
            Graphics::ScopedSaveState ss (g);
            g.addTransform (AffineTransform::scale (sc));
            drawInkCentredBoth (g, label, Font (FontOptions (labelFace)), 30.0f, 0.9f, { 0.0f, 0.0f },
                                Col::grey.interpolatedWith (Col::blue, jlimit (0.0f, 1.0f, colourMix)));
        }
        else if (icon != nullptr)
        {
            auto d = icon->createCopy();
            d->replaceColour (Colours::black, Col::grey.interpolatedWith (Col::blue, jlimit (0.0f, 1.0f, colourMix)));
            const float sc = 1.0f - (1.0f - 0.985f) * jlimit (0.0f, 1.0f, spring.p);   // même recul que le bouton
            d->draw (g, 1.0f, AffineTransform::scale (sc));   // viewBox 140 x 75 centré sur le bouton : placé tel quel, jamais étiré
        }
    }

    // zone de clic = îlot du bouton (140 x 75 design px, rayon 37.5) ; point en repère local centré
    static bool hit (Point<float> localDesign) noexcept
    {
        Path p; p.addRoundedRectangle (-70.0f, -37.5f, 140.0f, 75.0f, 37.5f);
        return p.contains (localDesign);
    }

    bool hitTest (int x, int y) override { return hit (toLocalDesign ({ (float) x, (float) y })); }
    void mouseDown (const MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) { if (onRightClick) onRightClick(); return; }
        down = true; startTimerHz (60);
    }
    void mouseUp (const MouseEvent& e) override
    {
        if (! down) return;
        const bool inside = hit (toLocalDesign (e.position));
        down = false;
        if (inside) { state = ! state; if (onToggle) onToggle (state); }
        startTimerHz (60);
    }

private:
    Point<float> toLocalDesign (Point<float> px) const noexcept
    {
        const float s = (float) getWidth() / 180.0f;
        return { (px.x - (float) getWidth() * 0.5f) / s, (px.y - (float) getHeight() * 0.5f) / s };
    }
    void timerCallback() override
    {
        const double now = Time::getMillisecondCounterHiRes() * 0.001;
        const float dt = lastTick > 0.0 ? (float) (now - lastTick) : 1.0f / 60.0f; lastTick = now;
        spring.step (down ? 1.0f : 0.0f, dt);
        colourMix += ((state ? 1.0f : 0.0f) - colourMix) * jmin (1.0f, dt * 14.0f);
        repaint();
        if (! down && spring.settled (0.0f) && std::abs (colourMix - (state ? 1.0f : 0.0f)) < 0.003f) { stopTimer(); lastTick = 0.0; }
    }
    Image frames; std::vector<Image> cache; std::unique_ptr<Drawable> icon; Point<float> centre; float frameScale = 1.0f;   // centre : centre design du bouton (info)
    PressSpring spring; float colourMix = 0.0f; bool state = false, down = false; double lastTick = 0.0;
};

} // namespace BreathSkin
