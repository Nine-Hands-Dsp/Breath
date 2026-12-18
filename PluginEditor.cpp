#include "PluginEditor.h"
#include "NineHandsDefaultSize.h"
#include "NineHandsStatusText.h"
#include "BinaryData.h"
#include <random>

// ---- niveaux des vu-metres (NINE HANDS | DSP) ---------------------------------------------------------------
// Lit le niveau crete accumule par le thread audio depuis la derniere image. REAPER envoie l'audio par paquets :
// une image sans paquet recu lisait 0 et faisait retomber le vu-metre, qui remontait a l'image suivante
// (scintillement). -1 = aucun bloc audio depuis la derniere lecture : on redonne la derniere valeur recue
// pendant ~5 images (~165 ms), puis 0 (transport arrete, piste muette).
#include <unordered_map>
#include <atomic>
static float nhTakeLevel (std::atomic<float>& a)
{
    struct Hold { float last = 0.0f; int idle = 0; };
    static auto* holds = new std::unordered_map<const void*, Hold>();      // thread de messages uniquement, jamais detruit
    auto& h = (*holds)[(const void*) &a];
    const float v = a.exchange (-1.0f);
    if (v >= 0.0f) { h.last = v; h.idle = 0; return v; }
    if (++h.idle < 5) return h.last;
    h.last = 0.0f;
    return 0.0f;
}
// --------------------------------------------------------------------------------------------------------------


using namespace juce;
using namespace BreathUi;
using BreathMenu::fnt;

//==============================================================================
//  Façade blanche : une seule source de lumière, en haut à gauche à 45°.
//  Pièces en relief : ombre portée vers le bas à droite + occlusion douce tout autour ;
//  pièces en creux : paroi haut gauche dans l'ombre, arête bas droite éclairée.
//==============================================================================
namespace
{
    double nowS() { return Time::getMillisecondCounterHiRes() * 0.001; }
    String dbStr (double d) { return (d > 0.0049 ? "+" : "") + String (d, 1) + " dB"; }
    String pcStr (float v) { return String ((int) std::round (v)) + " %"; }
    const float kLight = -MathConstants<float>::pi * 0.25f;     // direction de la lumière (depuis midi, sens horaire) : haut gauche

    // ombre portée + occlusion d'un rectangle arrondi en relief
    void raisedShadow (Graphics& g, Rectangle<float> r, float corner, float s, float lift = 1.0f)
    {
        Path p; p.addRoundedRectangle (r, corner);
        DropShadow (Colours::black.withAlpha (0.10f), jmax (1, (int) std::round (3.0f * s)), {}).drawForPath (g, p);                  // occlusion
        const int off = jmax (1, (int) std::round (3.2f * s * lift));
        DropShadow (Colour (0xff1d2a3a).withAlpha (0.17f), jmax (2, (int) std::round (11.0f * s * lift)), { off, off }).drawForPath (g, p);   // ombre portée (bas droite)
    }

    // relief : dégradé de lumière + biseau (arête haut gauche claire, bas droite sombre)
    void raisedBody (Graphics& g, Rectangle<float> r, float corner, Colour top, Colour bottom)
    {
        ColourGradient gr (top, r.getX(), r.getY(), bottom, r.getRight(), r.getBottom(), false);
        g.setGradientFill (gr);
        g.fillRoundedRectangle (r, corner);
        ColourGradient edge (Colours::white.withAlpha (0.95f), r.getX(), r.getY(), Colour (0xff8e99a6).withAlpha (0.55f), r.getRight(), r.getBottom(), false);
        edge.addColour (0.5, Colours::white.withAlpha (0.25f));
        g.setGradientFill (edge);
        g.drawRoundedRectangle (r.reduced (0.6f), corner, 1.2f);
    }

    // creux : fond, ombre intérieure sur la paroi haut gauche, arête bas droite éclairée
    void recessed (Graphics& g, Rectangle<float> r, float corner, float s, Colour fill)
    {
        g.setColour (Colours::white.withAlpha (0.9f));                                             // arête éclairée (bas droite)
        g.drawRoundedRectangle (r.translated (0.8f * s, 0.8f * s).reduced (-0.3f), corner, 1.2f);
        g.setColour (fill);
        g.fillRoundedRectangle (r, corner);
        Graphics::ScopedSaveState ss (g);
        Path clip; clip.addRoundedRectangle (r, corner);
        g.reduceClipRegion (clip);
        for (int i = 0; i < 4; ++i)                                                                // ombre intérieure (haut gauche)
        {
            const float o = (1.2f + (float) i * 1.1f) * s;
            g.setColour (Colour (0xff1d2a3a).withAlpha (0.075f - (float) i * 0.015f));
            g.drawRoundedRectangle (r.translated (o * 0.5f, o * 0.5f).expanded (o * 0.5f), corner + o * 0.5f, o);
        }
        g.setColour (Colour (0xff1d2a3a).withAlpha (0.16f));
        g.drawRoundedRectangle (r.reduced (0.4f), corner, 0.9f);
    }

    // gorge d'un anneau (creux en arc) : fond sombre, paroi haut gauche ombrée, arête bas droite claire
    void grooveArc (Graphics& g, Point<float> c, float rad, float a0, float a1, float w, float s)
    {
        auto arc = [&] (Point<float> cc, float rr, float ww, Colour col)
        {
            Path p; p.addCentredArc (cc.x, cc.y, rr, rr, 0.0f, a0, a1, true);
            g.setColour (col);
            g.strokePath (p, PathStrokeType (ww, PathStrokeType::curved, PathStrokeType::rounded));
        };
        arc (c + Point<float> (0.7f, 0.7f) * s, rad, w + 1.2f * s, Colours::white.withAlpha (0.95f));
        arc (c, rad, w, col::groove);
        arc (c - Point<float> (0.6f, 0.6f) * s, rad, w * 0.62f, Colour (0xff1d2a3a).withAlpha (0.12f));
    }

    // ombre d'un potard (ronde : identique quel que soit l'angle)
    void knobShadow (Graphics& g, Point<float> c, float R, float s)
    {
        const auto sc = c + Point<float> (0.13f * R, 0.13f * R);
        ColourGradient drop (Colour (0xff1d2a3a).withAlpha (0.30f), sc.x, sc.y, Colour (0xff1d2a3a).withAlpha (0.0f), sc.x + R * 1.38f, sc.y, true);
        drop.addColour (0.62, Colour (0xff1d2a3a).withAlpha (0.20f));
        g.setGradientFill (drop);
        g.fillEllipse (Rectangle<float> (R * 2.76f, R * 2.76f).withCentre (sc));
        ColourGradient ao (Colour (0xff1d2a3a).withAlpha (0.30f), c.x, c.y, Colour (0xff1d2a3a).withAlpha (0.0f), c.x + R + 5.0f * s, c.y, true);
        ao.addColour (jlimit (0.0, 1.0, (double) (R / (R + 5.0f * s))), Colour (0xff1d2a3a).withAlpha (0.26f));
        g.setGradientFill (ao);
        g.fillEllipse (Rectangle<float> ((R + 5.0f * s) * 2, (R + 5.0f * s) * 2).withCentre (c));
    }

    // maillon de chaîne (LINK)
    void paintChain (Graphics& g, Rectangle<float> r, Colour c, float w)
    {
        const float lw = r.getWidth() * 0.58f, lh = r.getHeight() * 0.62f;
        g.setColour (c);
        g.drawRoundedRectangle (Rectangle<float> (lw, lh).withCentre ({ r.getX() + lw * 0.5f, r.getCentreY() }), lh * 0.5f, w);
        g.drawRoundedRectangle (Rectangle<float> (lw, lh).withCentre ({ r.getRight() - lw * 0.5f, r.getCentreY() }), lh * 0.5f, w);
    }
}

//==============================================================================
//  Potard en verre dépoli
//==============================================================================
Knob::Knob (BreathEditor& e, String l) : label (std::move (l)), ed (e) {}

void Knob::attach (RangedAudioParameter* p)
{
    param = p;
    att = std::make_unique<ParameterAttachment> (*p, [this] (float v) { norm = param->convertTo0to1 (v); repaint(); });
    att->sendInitialUpdate();
    shownAngle = prevAngle = angleOf (norm);
}

float Knob::angleOf (float v) const { return MathConstants<float>::pi * (-0.75f + 1.5f * v); }
bool Knob::bipolar() const { return param != nullptr && param->getNormalisableRange().start < 0.0f; }
Point<float> Knob::centre() const { return { getWidth() * 0.5f, getHeight() * 0.5f }; }
// unité de dessin : les grands potards (MID / HIGH) se dessinent à l'échelle de leur taille (246 unités = 1)
float Knob::u() const { return showActivity ? (float) jmin (getWidth(), getHeight()) / 246.0f : ed.sc(); }
float Knob::breathRadius() const { return jmin (getWidth(), getHeight()) * 0.5f - 4.0f * u(); }
float Knob::ringRadius() const   { return showActivity ? breathRadius() - 9.0f * u() : jmin (getWidth(), getHeight()) * 0.5f - 4.5f * u(); }
float Knob::capRadius() const    { return ringRadius() - (showActivity ? 13.0f : 8.5f) * u(); }

String Knob::valueText() const
{
    if (param == nullptr) return {};
    return format ? format (param->convertFrom0to1 (norm)) : param->getCurrentValueAsText();
}

void Knob::tick()
{
    shownAngle = angleOf (norm);
    const int crests = 60;
    const float step = MathConstants<float>::twoPi / (float) crests;
    const float t = std::abs (shownAngle - prevAngle) / step;              // crans parcourus pendant l'image
    if (std::abs (shownAngle - prevAngle) > 1.0e-5f) blurDir = shownAngle > prevAngle ? -1.0f : 1.0f;
    prevAngle = shownAngle;
    const float lvl = jlimit (0.0f, 1.6f, (t - 0.15f) / 0.6f);
    const float nb = lvl > blur ? lvl : blur * 0.6f;                       // montée immédiate, retombée x 0,6 par image
    if (std::abs (nb - blur) > 0.002f) { blur = nb < 0.01f ? 0.0f : nb; repaint(); }
    const float na = activity > shownAct ? shownAct + (activity - shownAct) * 0.5f : shownAct + (activity - shownAct) * 0.12f;
    if (std::abs (na - shownAct) > 0.002f) { shownAct = na; repaint(); }
}

void Knob::paint (Graphics& g)
{
    const float s = u(), gl = ed.glow();
    const auto c = centre();
    const float a0 = angleOf (0.0f), a1 = angleOf (1.0f), a = shownAngle, from = bipolar() ? 0.0f : a0;
    const float ringW = (showActivity ? 5.0f : 3.6f) * s;

    // anneau de valeur : lumière bleue dans sa gorge (halo dosé par Glow)
    auto lit = [&] (float rr, float w, float x0, float x1, Colour cc, float level)
    {
        if (std::abs (x1 - x0) < 0.004f) return;
        Path v; v.addCentredArc (c.x, c.y, rr, rr, 0.0f, jmin (x0, x1), jmax (x0, x1), true);
        g.setColour (cc.withAlpha (0.10f * gl * level));
        g.strokePath (v, PathStrokeType (w * 3.6f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (cc.withAlpha (0.22f * gl * level));
        g.strokePath (v, PathStrokeType (w * 1.9f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (cc.withMultipliedAlpha (level));
        g.strokePath (v, PathStrokeType (w * 0.72f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (Colours::white.withAlpha (0.55f * level));
        g.strokePath (v, PathStrokeType (w * 0.22f, PathStrokeType::curved, PathStrokeType::rounded));
    };
    lit (ringRadius(), ringW, from, a, col::accent, 1.0f);
    if (showActivity && shownAct > 0.004f)
        lit (breathRadius(), 3.2f * s, a0, a0 + (a1 - a0) * jmin (1.0f, shownAct), col::accentHi, 0.9f);

    const float R = capRadius();
    const float bl = jmin (blur, 1.6f);
    // copies décalées le long du mouvement : flou des pièces qui tournent (trait, crans, graduations)
    auto blurred = [&] (int crestsPerTurn, std::function<void (float off, float alpha)> draw)
    {
        const int copies = bl > 0.01f ? 1 + (int) std::ceil (bl * 6.0f) : 1;
        const float spread = bl * MathConstants<float>::twoPi / (float) crestsPerTurn;
        for (int i = 0; i < copies; ++i)
        {
            const float off = copies > 1 ? blurDir * spread * ((float) i / (float) (copies - 1) - 0.5f) : 0.0f;
            draw (off, copies > 1 ? 1.7f / (float) copies : 1.0f);
        }
    };
    auto dirOf = [] (float an) { return Point<float> (std::sin (an), -std::cos (an)); };
    auto specular = [&] (float rr, float alpha)
    {
        const auto hp = c + Point<float> (-0.38f * rr, -0.40f * rr);
        ColourGradient sp (Colours::white.withAlpha (alpha), hp.x, hp.y, Colours::white.withAlpha (0.0f), hp.x + rr * 0.6f, hp.y, true);
        g.setGradientFill (sp);
        g.fillEllipse (Rectangle<float> (rr * 1.2f, rr * 1.2f).withCentre (hp));
    };
    auto bevelRing = [&] (Rectangle<float> r, Colour hi, Colour lo, float w)
    {
        ColourGradient bv (hi, r.getX(), r.getY(), lo, r.getRight(), r.getBottom(), false);
        g.setGradientFill (bv);
        g.drawEllipse (r.reduced (w * 0.5f), w);
    };

    {
        //------------------------------------------------ verre dépoli : disque translucide, point lumineux bleu qui diffuse dans le verre
        const auto br = Rectangle<float> (R * 2, R * 2).withCentre (c);
        ColourGradient glass (Colour (0xfffdfeff), br.getX(), br.getY(), Colour (0xffcdd6df), br.getRight(), br.getBottom(), false);
        g.setGradientFill (glass); g.fillEllipse (br);
        // légère cuvette centrale (le doigt s'y pose)
        ColourGradient dish (Colour (0xff1d2a3a).withAlpha (0.045f), c.x - R * 0.2f, c.y - R * 0.2f, Colour (0xff1d2a3a).withAlpha (0.0f), c.x + R * 0.45f, c.y + R * 0.45f, true);
        g.setGradientFill (dish); g.fillEllipse (Rectangle<float> (R * 1.2f, R * 1.2f).withCentre (c));
        bevelRing (br, Colours::white, Colour (0xff8f9aa6), 1.6f * s);
        bevelRing (br.reduced (R * 0.08f), Colour (0xffb8c2cc).withAlpha (0.6f), Colours::white.withAlpha (0.9f), 1.0f * s);
        specular (R, 0.7f);
        blurred (40, [&] (float off, float al)
        {
            const auto p = c + dirOf (a + off) * (R * 0.74f);
            ColourGradient halo (col::accent.withAlpha (0.35f * ed.glow() * al), p.x, p.y, col::accent.withAlpha (0.0f), p.x + R * 0.28f, p.y, true);
            g.setGradientFill (halo); g.fillEllipse (Rectangle<float> (R * 0.56f, R * 0.56f).withCentre (p));
            g.setColour (col::accent.withAlpha (al)); g.fillEllipse (Rectangle<float> (R * 0.11f, R * 0.11f).withCentre (p));
            g.setColour (Colours::white.withAlpha (0.8f * al)); g.fillEllipse (Rectangle<float> (R * 0.045f, R * 0.045f).withCentre (p));
        });
    }
}

void Knob::mouseDown (const MouseEvent& e)
{
    if (param == nullptr) return;
    if (e.mods.isPopupMenu()) { ed.showParamMidiMenu (param, param->getName (64)); return; }
    dragging = true; dragStart = norm;
    att->beginGesture();
    e.source.enableUnboundedMouseMovement (true);
}

void Knob::mouseDrag (const MouseEvent& e)
{
    if (! dragging || param == nullptr) return;
    const float k = e.mods.isShiftDown() ? 0.0008f : 0.0045f;
    const float v = jlimit (0.0f, 1.0f, dragStart - (float) e.getDistanceFromDragStartY() * k / jmax (0.6f, ed.sc()));
    att->setValueAsPartOfGesture (param->convertFrom0to1 (v));
}

void Knob::mouseUp (const MouseEvent& e)
{
    if (! dragging) return;
    dragging = false;
    att->endGesture();
    e.source.enableUnboundedMouseMovement (false);
}

void Knob::mouseDoubleClick (const MouseEvent&)
{
    if (param != nullptr) att->setValueAsCompleteGesture (param->convertFrom0to1 (param->getDefaultValue()));
}

void Knob::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    if (param == nullptr) return;
    const float step = (e.mods.isShiftDown() ? 0.005f : 0.03f) * (w.deltaY >= 0 ? 1.0f : -1.0f) * jmin (1.0f, std::abs (w.deltaY) * 4.0f);
    att->setValueAsCompleteGesture (param->convertFrom0to1 (jlimit (0.0f, 1.0f, norm + step)));
}

//==============================================================================
//  Écran « air » animé
//==============================================================================
Screen::Screen (BreathEditor& e) : ed (e) { setOpaque (false); setInterceptsMouseClicks (false, false); }

// position sur l'arc (0..1) d'un niveau d'aigus : -72 dBFS à gauche, 0 dBFS à droite
float Screen::frac (float db) const { return std::pow (jlimit (0.0f, 1.0f, (db + 72.0f) / 72.0f), 1.35f); }

void Screen::tick()
{
    auto& p = ed.proc;
    const bool on = p.prm.power->load() > 0.5f;
    const float target = on ? jmax (-90.0f, p.hfLevel.load()) : -90.0f;
    const float nl = target > level ? level + (target - level) * 0.55f : level + (target - level) * 0.12f;
    const float nm = mid  + ((on ? p.midBoost.load()  : 0.0f) - mid)  * 0.3f;
    const float nh = high + ((on ? p.highBoost.load() : 0.0f) - high) * 0.3f;
    const float nmist = mist + (jlimit (0.0f, 1.0f, (nm + nh) / 16.0f) - mist) * 0.08f;
    bool changed = std::abs (nl - level) > 0.05f || std::abs (nm - mid) > 0.01f || std::abs (nh - high) > 0.01f || std::abs (nmist - mist) > 0.002f;
    level = nl; mid = nm; high = nh; mist = nmist;
    // traînée de la comète
    const float f = frac (level);
    if (std::abs (trail[0] - f) > 0.0005f) changed = true;
    for (int i = 9; i > 0; --i) { if (std::abs (trail[i] - trail[i - 1]) > 0.0005f) changed = true; trail[i] = trail[i - 1]; }
    trail[0] = f;
    // respiration lente de la brume tant que de l'air est ajouté
    if (mist > 0.01f) { phase += 0.045f; changed = true; }
    if (changed) repaint();
}

void Screen::paint (Graphics& g)
{
    const float s = ed.sc(), gl = ed.glow();
    const auto b = getLocalBounds().toFloat();
    const float corner = 10.0f * s;
    Path clip; clip.addRoundedRectangle (b, corner);
    g.reduceClipRegion (clip);

    // verre sombre
    ColourGradient bg (Colour (0xff10151b), 0, 0, Colour (0xff040608), 0, b.getHeight(), false);
    g.setGradientFill (bg); g.fillRect (b);

    // arc : centre sous l'écran, ± 68°
    const float Ra = 196.0f * s, span = 1.19f;
    const auto cc = Point<float> (b.getCentreX(), 44.0f * s + Ra);
    auto pos = [&] (float f, float r) { const float an = -span + 2.0f * span * f; return cc + Point<float> (std::sin (an), -std::cos (an)) * r; };

    // brume bleue sous l'arc : respire avec l'air ajouté (halo rond aplati, aucun bord visible)
    {
        const float breathe = 0.82f + 0.18f * std::sin (phase);
        const float a = (0.07f + 0.34f * mist * breathe) * (0.5f + 0.5f * gl);
        const auto c = Point<float> (b.getCentreX(), b.getBottom() + 10.0f * s);
        Graphics::ScopedSaveState ss (g);
        g.addTransform (AffineTransform::scale (1.0f, 0.42f, c.x, c.y));
        ColourGradient m (col::accent.withAlpha (a), c.x, c.y, col::accent.withAlpha (0.0f), c.x + 300.0f * s, c.y, true);
        m.addColour (0.4, col::accent.withAlpha (a * 0.42f));
        g.setGradientFill (m);
        g.fillEllipse (Rectangle<float> (600.0f * s, 600.0f * s).withCentre (c));
    }

    // arc de points : niveau des aigus
    auto colAt = [] (float f)
    {
        if (f < 0.60f) return col::accentDeep.interpolatedWith (col::accent, f / 0.60f);
        if (f < 0.82f) return col::accent.interpolatedWith (Colour (0xffd6f1ff), (f - 0.60f) / 0.22f);
        if (f < 0.92f) return Colour (0xffd6f1ff).interpolatedWith (col::amber, (f - 0.82f) / 0.10f);
        return col::amber.interpolatedWith (col::red, jmin (1.0f, (f - 0.92f) / 0.08f));
    };
    const int N = 73;
    const float lit = trail[0];
    for (int i = 0; i < N; ++i)
    {
        const float f = (float) i / (float) (N - 1);
        const auto p = pos (f, Ra);
        const float d = (i % 6 == 0 ? 3.6f : 2.5f) * s;
        if (f <= lit + 0.0001f)
        {
            const auto c = colAt (f);
            g.setColour (c.withAlpha (0.22f * gl)); g.fillEllipse (Rectangle<float> (d * 3.4f, d * 3.4f).withCentre (p));
            g.setColour (c); g.fillEllipse (Rectangle<float> (d, d).withCentre (p));
        }
        else { g.setColour (Colour (0xff27303a)); g.fillEllipse (Rectangle<float> (d, d).withCentre (p)); }
    }
    // graduations
    g.setFont (ed.font (3, 8.0f * s));
    for (int db : { -60, -48, -36, -24, -12, -6, 0 })
    {
        const auto p = pos (frac ((float) db), Ra - 16.0f * s);
        g.setColour (Colour (0xff5b6674));
        g.drawText (String (db), Rectangle<float> (30 * s, 11 * s).withCentre (p), Justification::centred, false);
    }
    // comète : traînée puis tête lumineuse
    for (int i = 9; i >= 1; --i)
    {
        const auto p = pos (trail[i], Ra);
        g.setColour (col::accentHi.withAlpha (0.35f * (1.0f - (float) i / 10.0f)));
        g.fillEllipse (Rectangle<float> (5.5f * s, 5.5f * s).withCentre (p));
    }
    if (level > -89.0f)
    {
        const auto p = pos (lit, Ra);
        ColourGradient h (col::accentHi.withAlpha (0.75f * gl), p.x, p.y, col::accentHi.withAlpha (0.0f), p.x + 18.0f * s, p.y, true);
        g.setGradientFill (h); g.fillEllipse (Rectangle<float> (36.0f * s, 36.0f * s).withCentre (p));
        g.setColour (Colours::white); g.fillEllipse (Rectangle<float> (7.0f * s, 7.0f * s).withCentre (p));
    }

    // arcs intérieurs : air ajouté (MID, HIGH), de 0 à +12 dB
    auto inner = [&] (float r, float v, Colour c, const String& name)
    {
        Path t; t.addCentredArc (cc.x, cc.y, r, r, 0.0f, -span, span, true);
        g.setColour (Colour (0xff171d25));
        g.strokePath (t, PathStrokeType (3.2f * s, PathStrokeType::curved, PathStrokeType::rounded));
        const float f = jlimit (0.0f, 1.0f, v / 12.0f);
        if (f > 0.003f)
        {
            Path a; a.addCentredArc (cc.x, cc.y, r, r, 0.0f, -span, -span + 2.0f * span * f, true);
            g.setColour (c.withAlpha (0.25f * gl));
            g.strokePath (a, PathStrokeType (8.0f * s, PathStrokeType::curved, PathStrokeType::rounded));
            g.setColour (c);
            g.strokePath (a, PathStrokeType (3.2f * s, PathStrokeType::curved, PathStrokeType::rounded));
        }
        ignoreUnused (name);
    };
    inner (Ra - 36.0f * s, mid, col::accent, "MID");
    inner (Ra - 47.0f * s, high, col::accentHi, "HIGH");

    // niveau des aigus en grand, au centre sous l'arc
    {
        g.setFont (ed.font (2, 7.2f * s).withExtraKerningFactor (0.26f));
        g.setColour (Colour (0xff6b7684));
        g.drawText ("HF LEVEL", Rectangle<float> (b.getCentreX() - 80 * s, 154 * s, 160 * s, 11 * s), Justification::centred, false);
        g.setFont (ed.font (3, 30.0f * s));
        g.setColour (Colour (0xffeaf6ff));
        g.drawText (level > -89.0f ? String (level, 1) : String ("-inf"), Rectangle<float> (b.getCentreX() - 110 * s, 166 * s, 220 * s, 36 * s), Justification::centred, false);
        g.setFont (ed.font (1, 8.0f * s).withExtraKerningFactor (0.2f));
        g.setColour (Colour (0xff6b7684));
        g.drawText ("dBFS  " + String::charToString (0xB7) + "  ABOVE 3 kHz", Rectangle<float> (b.getCentreX() - 110 * s, 202 * s, 220 * s, 12 * s), Justification::centred, false);
    }
    // air ajouté : MID à gauche, HIGH à droite
    auto side = [&] (bool left, const String& name, float v, Colour c)
    {
        const auto r = left ? Rectangle<float> (20 * s, 16 * s, 150 * s, 50 * s) : Rectangle<float> (b.getRight() - 170 * s, 16 * s, 150 * s, 50 * s);
        const auto j = left ? Justification::centredLeft : Justification::centredRight;
        g.setFont (ed.font (2, 7.2f * s).withExtraKerningFactor (0.24f));
        g.setColour (Colour (0xff6b7684));
        g.drawText (name, r.withHeight (11 * s).withTrimmedLeft (left ? 12 * s : 0.0f).withTrimmedRight (left ? 0.0f : 12 * s), j, false);
        const auto dot = Rectangle<float> (6 * s, 6 * s).withCentre ({ left ? r.getX() + 3 * s : r.getRight() - 3 * s, r.getY() + 5.5f * s });
        g.setColour (c.withAlpha (0.3f * gl)); g.fillEllipse (dot.expanded (2.5f * s));
        g.setColour (c); g.fillEllipse (dot);
        g.setFont (ed.font (3, 17.0f * s));
        g.setColour (c);
        g.drawText (dbStr (v), r.withTrimmedTop (13 * s).withHeight (22 * s), j, false);
    };
    side (true, "MID AIR ADDED", mid, col::accent);
    side (false, "HIGH AIR ADDED", high, col::accentHi);

    // reflet du verre (fixe, lumière en haut à gauche)
    ColourGradient gl2 (Colours::white.withAlpha (0.07f), 0, 0, Colours::white.withAlpha (0.0f), b.getWidth() * 0.35f, b.getHeight() * 0.9f, false);
    g.setGradientFill (gl2);
    Path refl; refl.startNewSubPath (0, 0); refl.lineTo (b.getWidth() * 0.42f, 0); refl.lineTo (b.getWidth() * 0.16f, b.getHeight()); refl.lineTo (0, b.getHeight()); refl.closeSubPath();
    g.fillPath (refl);
}

//==============================================================================
//  Vumètre de sortie : crête (trait) + RMS (barre), dans un écran en creux
//==============================================================================
Meter::Meter (BreathEditor& e) : ed (e) { setOpaque (false); }

float Meter::yOf (float db, Rectangle<float> r) const
{
    const float t = std::pow (jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f), 1.6f);
    return r.getBottom() - t * r.getHeight();
}

Rectangle<float> Meter::barsArea() const
{
    const float s = ed.sc();
    return { 14 * s, 22 * s, 38 * s, (float) getHeight() - 46 * s };
}

void Meter::tick()
{
    auto& p = ed.proc;
    const double t = nowS();
    bool changed = false;
    for (int c = 0; c < 2; ++c)
    {
        const float pk = nhTakeLevel (p.outPeak[c]);
        const int cnt = p.outMsCount[c].exchange (0);
        const float ms = p.outMs[c].exchange (0.0f);
        const float pkDb = (float) Decibels::gainToDecibels (pk, -90.0f);
        const float rmsDb = cnt > 0 ? (float) (10.0 * std::log10 (ms / (double) cnt + 1e-12)) : -90.0f;
        const float np = pkDb > peak[c] ? pkDb : jmax (-90.0f, peak[c] - 1.6f);
        const float nr = cnt > 0 ? rms[c] + (jmax (-90.0f, rmsDb) - rms[c]) * 0.22f : rms[c];
        if (pkDb > hold[c] || t - holdT[c] > 1.5) { hold[c] = jmax (pkDb, -90.0f); holdT[c] = t; changed = true; }
        if (pkDb > maxPeak) { maxPeak = pkDb; changed = true; }
        if (std::abs (np - peak[c]) > 0.05f || std::abs (nr - rms[c]) > 0.05f) changed = true;
        peak[c] = np; rms[c] = nr;
    }
    if (p.clipped.exchange (false)) { clipGlow = 1.0f; changed = true; }
    else if (clipGlow > 0.0f) { clipGlow = jmax (0.0f, clipGlow - 0.02f); changed = true; }
    if (changed) repaint();
}

void Meter::mouseDown (const MouseEvent&) { maxPeak = -90.0f; clipGlow = 0.0f; for (auto& h : hold) h = -90.0f; repaint(); }

void Meter::paint (Graphics& g)
{
    const float s = ed.sc();
    const auto bars = barsArea();
    const float bw = 15.0f * s, gap = 8.0f * s;
    for (int c = 0; c < 2; ++c)
    {
        const auto r = Rectangle<float> (bars.getX() + (float) c * (bw + gap), bars.getY(), bw, bars.getHeight());
        const float yr = yOf (rms[c], r);
        if (yr < r.getBottom() - 0.5f)
        {
            const auto fill = r.withTop (yr).reduced (1.2f * s, 0).withTrimmedBottom (1.2f * s);
            g.setColour (col::accent.withAlpha (0.18f * ed.glow()));
            g.fillRoundedRectangle (fill.expanded (2.0f * s), 3.0f * s);
            ColourGradient gr (col::accentDeep, 0, r.getBottom(), col::accentHi, 0, yOf (-6.0f, r), false);
            g.setGradientFill (gr);
            g.fillRoundedRectangle (fill, 1.5f * s);
            if (rms[c] > -6.0f) { g.setColour (col::amber); g.fillRect (fill.withBottom (yOf (-6.0f, r))); }
        }
        if (peak[c] > -60.0f)
        {
            g.setColour (peak[c] > -0.1f ? col::red : col::ink);
            g.fillRect (Rectangle<float> (r.getX() + 1.2f * s, yOf (peak[c], r) - 1.0f * s, r.getWidth() - 2.4f * s, 2.0f * s));
        }
        if (hold[c] > -60.0f)
        {
            g.setColour ((hold[c] > -0.1f ? col::red : col::accentDeep).withAlpha (0.7f));
            g.fillRect (Rectangle<float> (r.getX() + 1.2f * s, yOf (hold[c], r) - 0.5f * s, r.getWidth() - 2.4f * s, 1.0f * s));
        }
    }
    // valeurs
    const auto info = Rectangle<float> (bars.getRight() + 34 * s, bars.getY(), (float) getWidth() - bars.getRight() - 40 * s, bars.getHeight());
    auto dbt = [] (float d) { return d <= -89.0f ? String ("-inf") : String (d, 1); };
    g.setFont (ed.font (3, 11.0f * s));
    g.setColour (maxPeak > -0.1f ? col::red : col::ink);
    g.drawText (dbt (maxPeak), Rectangle<float> (info.getX() - 10 * s, info.getY() + 11 * s, info.getWidth() + 10 * s, 14 * s), Justification::centredRight, false);
    g.setColour (col::accentDeep);
    g.drawText (dbt (jmax (rms[0], rms[1])), Rectangle<float> (info.getX() - 10 * s, info.getY() + 43 * s, info.getWidth() + 10 * s, 14 * s), Justification::centredRight, false);
    const auto led = Rectangle<float> (7.0f * s, 7.0f * s).withCentre ({ info.getRight() - 4.0f * s, info.getY() + 76.0f * s });
    if (clipGlow > 0.01f)
    {
        g.setColour (col::red.withAlpha (0.25f * clipGlow * ed.glow()));
        g.fillEllipse (led.expanded (4.0f * s));
    }
    g.setColour (Colour (0xffc9b9bb).interpolatedWith (col::red, clipGlow));
    g.fillEllipse (led);
    g.setColour (Colours::white.withAlpha (0.6f));
    g.fillEllipse (led.reduced (led.getWidth() * 0.3f).translated (-0.8f * s, -0.8f * s));
}

//==============================================================================
//  Fenêtre
//==============================================================================
BreathEditor::BreathEditor (BreathProcessor& p)
    : AudioProcessorEditor (p), proc (p), meter (*this), screen (*this),
      midKnob (*this, "MID AIR"), highKnob (*this, "HIGH AIR"), trimKnob (*this, "TRIM")
{
    fonts.reg  = Typeface::createSystemTypefaceFor (BinaryData::PoppinsRegular_ttf, BinaryData::PoppinsRegular_ttfSize);
    fonts.med  = Typeface::createSystemTypefaceFor (BinaryData::PoppinsMedium_ttf, BinaryData::PoppinsMedium_ttfSize);
    fonts.bold = Typeface::createSystemTypefaceFor (BinaryData::PoppinsBold_ttf, BinaryData::PoppinsBold_ttfSize);
    mono       = Typeface::createSystemTypefaceFor (BinaryData::IBMPlexMonoSemiBold_ttf, BinaryData::IBMPlexMonoSemiBold_ttfSize);
    menuLnf.f = fonts;
    logo = Drawable::createFromImageData (BinaryData::NineHandsLogoBlack_svg, BinaryData::NineHandsLogoBlack_svgSize);

    setOpaque (true);
    addAndMakeVisible (meter);
    addAndMakeVisible (screen);
    auto& ap = proc.apvts;
    midKnob.attach (ap.getParameter ("midAir"));   midKnob.format = pcStr;  midKnob.showActivity = true;
    highKnob.attach (ap.getParameter ("highAir")); highKnob.format = pcStr; highKnob.showActivity = true;
    trimKnob.attach (ap.getParameter ("trim"));    trimKnob.format = [] (float v) { return dbStr (v); };
    for (auto* k : { &midKnob, &highKnob, &trimKnob }) addAndMakeVisible (k);

    setResizable (true, true);
    setResizeLimits (kW, kH, kMaxW, kMaxH);
    getConstrainer()->setFixedAspectRatio ((double) kW / kH);
    setScaleIndex (nhsize::openIndex ("Breath", proc.uiSizeIdx.load(), 3));

    for (auto* prm : proc.getParameters()) lastVals.push_back (prm->getValue());
    powerGlow = proc.prm.power->load() > 0.5f ? 1.0f : 0.0f;
    linkGlow = proc.prm.link->load() > 0.5f ? 1.0f : 0.0f;
    rebuildBackground();
    startTimerHz (30);
}

BreathEditor::~BreathEditor() { stopTimer(); hostLock.detach(); }

Font BreathEditor::font (int w, float h) const
{
    if (w == 3) return fnt (mono, h);
    return fnt (w == 0 ? fonts.reg : w == 1 ? fonts.med : fonts.bold, h);
}

void BreathEditor::setScaleIndex (int idx)
{
    static const int ws[3] = { kW, 975, 1300 };
    setSize (ws[jlimit (0, 2, idx)], ws[jlimit (0, 2, idx)] * kH / kW);
}

void BreathEditor::resized()
{
    const float s = sc();
    auto R = [s] (float x, float y, float w, float h) { return Rectangle<float> (x * s, y * s, w * s, h * s).toNearestInt(); };
    screen.setBounds (R (24, 72, 568, 268));
    midKnob.setBounds (R (138, 350, 124, 124));
    highKnob.setBounds (R (354, 350, 124, 124));
    meter.setBounds (R (626, 82, 132, 300));
    trimKnob.setBounds (R (660, 404, 64, 64));
    hostLock.setMinimumSize (kW, kH);
    resizeSettle = 3;                                  // fond reconstruit par le timer, jamais dans paint
}

// ------------------------------------------------------------------ zones de la façade
Rectangle<float> BreathEditor::pill() const      { const float s = sc(); return Rectangle<float> (236 * s, 24 * s).withCentre ({ 486 * s, 27 * s }); }
Rectangle<float> BreathEditor::pillPrev() const  { const auto p = pill(); return p.withWidth (p.getHeight() * 0.9f); }
Rectangle<float> BreathEditor::pillNext() const  { const auto p = pill(); return p.withTrimmedLeft (p.getWidth() - p.getHeight() * 0.9f); }
Rectangle<float> BreathEditor::powerRect() const { const float s = sc(); return Rectangle<float> (24 * s, 24 * s).withCentre ({ 752 * s, 27 * s }); }
Rectangle<float> BreathEditor::linkRect() const  { const float s = sc(); return Rectangle<float> (46 * s, 24 * s).withCentre ({ 308 * s, 412 * s }); }

// ------------------------------------------------------------------ fond précalculé : façade, reliefs, creux, ombres, occlusion, sérigraphie
void BreathEditor::paintStatic (Graphics& g)
{
    const float s = sc();
    const auto all = getLocalBounds().toFloat();
    // façade : éclairement fort en haut à gauche qui décroît vers le bas à droite, reflet satiné perpendiculaire
    {
        const float d = all.getWidth() + all.getHeight();
        ColourGradient lit (col::faceLit, 0, 0, col::faceShade, d * 0.5f, d * 0.5f, false);
        lit.addColour (0.45, col::face);
        g.setGradientFill (lit); g.fillRect (all);
        const float c = d * 0.34f;
        ColourGradient sat (Colours::transparentWhite, c * 0.5f - d * 0.07f, c * 0.5f - d * 0.07f, Colours::transparentWhite, c * 0.5f + d * 0.07f, c * 0.5f + d * 0.07f, false);
        sat.addColour (0.5, Colours::white.withAlpha (0.10f));
        g.setGradientFill (sat); g.fillRect (all);
    }

    // en-tête : logo NINE HANDS | DSP (noir sur façade claire) + nom
    if (auto* lg = logo.get())
        lg->drawWithin (g, Rectangle<float> (18 * s, 21 * s, 132 * s, 12 * s), RectanglePlacement::xLeft | RectanglePlacement::yMid, 0.92f);
    g.setColour (col::ink.withAlpha (0.22f));
    g.fillRect (Rectangle<float> (162 * s, 18 * s, 1.0f, 18 * s));
    g.setColour (col::ink);
    g.setFont (font (2, 18 * s));
    g.drawText ("Breath", Rectangle<float> (174 * s, 16 * s, 80 * s, 22 * s), Justification::centredLeft, false);
    g.setColour (col::dim);
    g.setFont (font (1, 7.6f * s).withExtraKerningFactor (0.2f));
    g.drawText ("DYNAMIC AIR", Rectangle<float> (246 * s, 19 * s, 110 * s, 18 * s), Justification::centredLeft, false);

    // pastille presets (en creux) et interrupteur (en relief)
    recessed (g, pill(), pill().getHeight() * 0.5f, s, Colour (0xffe1e6eb));
    {
        const auto r = powerRect();
        knobShadow (g, r.getCentre(), r.getWidth() * 0.5f, s);
        ColourGradient body (Colours::white, r.getX(), r.getY(), Colour (0xffc6cdd5), r.getRight(), r.getBottom(), false);
        g.setGradientFill (body); g.fillEllipse (r);
        ColourGradient bev (Colours::white, r.getX(), r.getY(), Colour (0xff98a3af), r.getRight(), r.getBottom(), false);
        g.setGradientFill (bev); g.drawEllipse (r.reduced (0.6f), 1.2f);
    }

    // panneaux en relief
    const auto pa = Rectangle<float> (10 * s, 54 * s, 596 * s, 476 * s), pb = Rectangle<float> (614 * s, 54 * s, 156 * s, 476 * s);
    for (auto r : { pa, pb }) raisedShadow (g, r, 8.0f * s, s, 1.0f);
    for (auto r : { pa, pb }) raisedBody (g, r, 8.0f * s, Colour (0xfffafbfc), Colour (0xffe6eaee));
    g.setFont (font (2, 8.0f * s).withExtraKerningFactor (0.2f));
    g.setColour (col::dim);
    g.drawText ("AIR", Rectangle<float> (24 * s, 62 * s, 100 * s, 12 * s), Justification::centredLeft, false);
    g.drawText ("OUTPUT", Rectangle<float> (626 * s, 62 * s, 100 * s, 12 * s), Justification::centredLeft, false);

    // potards : gorges des anneaux, ombre portée et occlusion (rondes, donc identiques à tous les angles)
    for (auto* k : { &midKnob, &highKnob, &trimKnob })
    {
        const auto c = k->getPosition().toFloat() + k->centre();
        const float a0 = k->angleOf (0.0f), a1 = k->angleOf (1.0f);
        const float ku = k->u();
        grooveArc (g, c, k->ringRadius(), a0, a1, (k->showActivity ? 5.0f : 3.6f) * ku, ku);
        if (k->showActivity) grooveArc (g, c, k->breathRadius(), a0, a1, 3.2f * ku, ku);
        // repères 0 / 50 / 100 (ou -12 / 0 / +12)
        for (float v : { 0.0f, 0.5f, 1.0f })
        {
            const float an = k->angleOf (v), rr = k->ringRadius() + (k->showActivity ? 4.6f : 3.5f) * ku;
            g.setColour (col::faint);
            g.fillEllipse (Rectangle<float> (1.8f * ku, 1.8f * ku).withCentre (c + Point<float> (std::sin (an), -std::cos (an)) * rr));
        }
        knobShadow (g, c, k->capRadius(), ku);
    }
    // légendes fixes des potards
    auto caption = [&] (const Knob& k, const String& hint)
    {
        const float cx = (float) k.getBounds().getCentreX();
        g.setFont (font (2, 9.0f * s).withExtraKerningFactor (0.22f));
        g.setColour (col::ink);
        g.drawText (k.label, Rectangle<float> (cx - 100 * s, 476 * s, 200 * s, 12 * s), Justification::centred, false);
        g.setFont (font (0, 8.0f * s).withExtraKerningFactor (0.08f));
        g.setColour (col::dim);
        g.drawText (hint, Rectangle<float> (cx - 120 * s, 508 * s, 240 * s, 11 * s), Justification::centred, false);
    };
    caption (midKnob,  "PRESENCE  " + String::charToString (0xB7) + "  3 - 9 kHz");
    caption (highKnob, "AIR  " + String::charToString (0xB7) + "  9 kHz +");
    g.setFont (font (2, 8.0f * s).withExtraKerningFactor (0.2f));
    g.setColour (col::dim);
    g.drawText ("TRIM", Rectangle<float> ((float) trimKnob.getBounds().getCentreX() - 50 * s, 474 * s, 100 * s, 12 * s), Justification::centred, false);

    // LINK (bouton en relief entre les deux potards)
    {
        const auto r = linkRect();
        g.setColour (col::faint.withAlpha (0.8f));
        g.fillRect (Rectangle<float> (r.getX() - 11 * s, r.getCentreY() - 0.5f * s, 8 * s, 1.0f * s));
        g.fillRect (Rectangle<float> (r.getRight() + 3 * s, r.getCentreY() - 0.5f * s, 8 * s, 1.0f * s));
        raisedShadow (g, r, r.getHeight() * 0.5f, s, 0.55f);
        raisedBody (g, r, r.getHeight() * 0.5f, Colours::white, Colour (0xffd5dbe1));
        g.setFont (font (2, 7.2f * s).withExtraKerningFactor (0.22f));
        g.setColour (col::dim);
        g.drawText ("LINK", r.withY (r.getBottom() + 6 * s).withHeight (10 * s).expanded (10 * s, 0), Justification::centred, false);
    }

    // écran « air » : en creux dans la façade
    recessed (g, screen.getBounds().toFloat().expanded (1.0f * s), 9.0f * s, s, Colour (0xff0a0d11));

    // vumètre : écran en creux, pistes, échelle et intitulés
    {
        const auto mb = meter.getBounds().toFloat();
        recessed (g, mb, 6.0f * s, s, Colour (0xffe3e8ed));
        const auto bars = meter.barsArea() + mb.getPosition();
        const float bw = 15.0f * s, gap = 8.0f * s;
        g.setFont (font (2, 7.0f * s).withExtraKerningFactor (0.15f));
        for (int c = 0; c < 2; ++c)
        {
            const auto r = Rectangle<float> (bars.getX() + (float) c * (bw + gap), bars.getY(), bw, bars.getHeight());
            g.setColour (col::dim);
            g.drawText (c == 0 ? "L" : "R", r.withY (mb.getY() + 7 * s).withHeight (11 * s), Justification::centred, false);
            recessed (g, r, 2.5f * s, s * 0.6f, Colour (0xffd3dae1));
        }
        g.setFont (font (3, 7.0f * s));
        for (int db : { 0, -6, -12, -18, -24, -36, -48, -60 })
        {
            const float t = std::pow ((float) (db + 60) / 60.0f, 1.6f), y = bars.getBottom() - t * bars.getHeight();
            g.setColour (col::faint);
            g.fillRect (Rectangle<float> (bars.getRight() + 1.5f * s, y - 0.5f, 4.0f * s, 1.0f));
            g.setColour (col::dim);
            g.drawText (String (db), Rectangle<float> (bars.getRight() + 6 * s, y - 5 * s, 24 * s, 10 * s), Justification::centredLeft, false);
        }
        const auto info = Rectangle<float> (bars.getRight() + 34 * s, bars.getY(), mb.getRight() - bars.getRight() - 40 * s, bars.getHeight());
        g.setFont (font (2, 6.6f * s).withExtraKerningFactor (0.18f));
        g.setColour (col::dim);
        g.drawText ("PEAK", Rectangle<float> (info.getX(), info.getY() + 2 * s, info.getWidth(), 9 * s), Justification::centredRight, false);
        g.drawText ("RMS",  Rectangle<float> (info.getX(), info.getY() + 34 * s, info.getWidth(), 9 * s), Justification::centredRight, false);
        g.drawText ("CLIP", Rectangle<float> (info.getX() - 10 * s, info.getY() + 72 * s, info.getWidth() - 4 * s, 9 * s), Justification::centredRight, false);
        g.setFont (font (1, 6.8f * s).withExtraKerningFactor (0.15f));
        g.drawText ("dBFS", Rectangle<float> (bars.getX(), bars.getBottom() + 6 * s, 60 * s, 12 * s), Justification::centredLeft, false);
    }
}

void BreathEditor::rebuildBackground()
{
    if (getWidth() <= 0 || getHeight() <= 0) return;
    const float k = jmax (1.0f, Component::getApproximateScaleFactorForComponent (this));
    const int W = (int) std::ceil (getWidth() * k), H = (int) std::ceil (getHeight() * k);
    Image im (Image::RGB, W, H, true);
    {
        Graphics g (im);
        g.addTransform (AffineTransform::scale (k));
        paintStatic (g);
    }
    // grain de peinture fin (laque blanche), identique à chaque reconstruction
    {
        Image::BitmapData bd (im, Image::BitmapData::readWrite);
        std::mt19937 rng (7); std::uniform_int_distribution<int> nd (-3, 3);
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
            {
                const auto c = bd.getPixelColour (x, y);
                const int n = nd (rng);
                bd.setPixelColour (x, y, Colour ((uint8) jlimit (0, 255, c.getRed() + n), (uint8) jlimit (0, 255, c.getGreen() + n), (uint8) jlimit (0, 255, c.getBlue() + n)));
            }
    }
    bg = im; bgScale = k; bgBounds = getLocalBounds();
    repaint();
}

void BreathEditor::paintKnobCaption (Graphics& g, const Knob& k)
{
    const float s = sc();
    const float cx = (float) k.getBounds().getCentreX();
    const bool small = ! k.showActivity;
    g.setFont (font (1, (small ? 11.0f : 13.0f) * s));
    g.setColour (col::accentDeep);
    g.drawText (k.valueText(), Rectangle<float> (cx - 100 * s, (small ? 486.0f : 488.0f) * s, 200 * s, (small ? 16.0f : 18.0f) * s), Justification::centred, false);
}

void BreathEditor::paint (Graphics& g)
{
    lastPaint = nowS(); pendingSince = 0;
    const float s = sc();
    if (bg.isValid()) g.drawImage (bg, getLocalBounds().toFloat());
    else g.fillAll (col::face);

    // presets / ligne d'état
    {
        const auto p = pill();
        const float a = 1.0f - statusAlpha;
        g.setFont (font (1, 12.0f * s));
        if (a > 0.01f)
        {
            g.setColour (col::ink.withAlpha (a));
            g.drawFittedText (proc.presetName + (proc.presetDirty.load() ? " *" : ""), p.reduced (p.getHeight() * 0.95f, 0).toNearestInt(), Justification::centred, 1, 0.8f);
            for (int side = 0; side < 2; ++side)
            {
                const auto r = side == 0 ? pillPrev() : pillNext();
                const bool hl = hoverZone == (side == 0 ? 1 : 2);
                Path t;
                const float cx = r.getCentreX() + (side == 0 ? 2.0f : -2.0f) * s, cy = r.getCentreY(), h = 5.5f * 0.548f * s * 1.75f;
                if (side == 0) t.addTriangle (cx + h * 0.6f, cy - h, cx + h * 0.6f, cy + h, cx - h * 0.8f, cy);
                else           t.addTriangle (cx - h * 0.6f, cy - h, cx - h * 0.6f, cy + h, cx + h * 0.8f, cy);
                g.setColour ((hl ? col::accent : col::dim).withMultipliedAlpha (a));
                g.fillPath (t);
            }
        }
        if (statusAlpha > 0.01f)
        {
            g.setColour (col::accentDeep.withAlpha (statusAlpha));
            nhstatus::draw (g, status, p.reduced (p.getHeight() * 0.5f, 0), Justification::centred);
        }
    }

    // suréchantillonnage (rappel discret)
    g.setFont (font (1, 7.2f * s).withExtraKerningFactor (0.2f));
    g.setColour (col::dim);
    g.drawText ("OVERSAMPLING " + String (BreathProcessor::osFactor ((int) proc.prm.quality->load())) + "X",
                Rectangle<float> (612 * s, 19 * s, 118 * s, 16 * s), Justification::centredRight, false);

    // interrupteur : symbole bleu allumé, halo dosé par Glow
    {
        const auto r = powerRect();
        if (powerGlow > 0.01f)
        {
            g.setColour (col::accent.withAlpha (0.16f * glow() * powerGlow));
            g.drawEllipse (r.reduced (2.2f * s), 3.2f * s);
        }
        BreathMenu::drawIco (g, BreathMenu::icoBypass, r.reduced (5.5f * s), col::faint.interpolatedWith (col::accent, powerGlow));
    }

    // LINK
    {
        const auto r = linkRect();
        if (linkGlow > 0.01f)
        {
            g.setColour (col::accent.withAlpha (0.10f * glow() * linkGlow));
            g.fillRoundedRectangle (r.reduced (2.0f * s), r.getHeight() * 0.5f - 2.0f * s);
            g.setColour (col::accent.withAlpha (0.55f * linkGlow));
            g.drawRoundedRectangle (r.reduced (1.6f * s), r.getHeight() * 0.5f - 1.6f * s, 1.0f * s);
        }
        paintChain (g, r.withSizeKeepingCentre (20 * s, 10 * s), col::faint.interpolatedWith (col::accent, linkGlow), 1.7f * s);
    }

    // valeurs sous les potards
    paintKnobCaption (g, midKnob);
    paintKnobCaption (g, highKnob);
    paintKnobCaption (g, trimKnob);
}

void BreathEditor::mouseMove (const MouseEvent& e)
{
    const int z = pillPrev().contains (e.position) ? 1 : pillNext().contains (e.position) ? 2 : 0;
    if (z != hoverZone) { hoverZone = z; repaint (pill().expanded (4).toNearestInt()); }
}

bool BreathEditor::toggleParam (const char* id)
{
    auto* p = proc.apvts.getParameter (id);
    const bool on = p->getValue() < 0.5f;
    p->beginChangeGesture(); p->setValueNotifyingHost (on ? 1.0f : 0.0f); p->endChangeGesture();
    return on;
}

void BreathEditor::mouseDown (const MouseEvent& e)
{
    const auto p = e.position;
    if (e.mods.isPopupMenu())
    {
        if (linkRect().expanded (6.0f * sc()).contains (p)) { showParamMidiMenu (proc.apvts.getParameter ("link"), "Link"); return; }
        if (powerRect().contains (p)) { showParamMidiMenu (proc.apvts.getParameter ("power"), "Power"); return; }
        showMainMenu();
        return;
    }
    if (pill().contains (p))
    {
        if (statusAlpha > 0.05f) { statusTime = -10.0; return; }
        if (pillPrev().contains (p)) prevNextPreset (-1);
        else if (pillNext().contains (p)) prevNextPreset (1);
        else
        {
            PopupMenu m; m.setLookAndFeel (&menuLnf);
            BreathMenu::addHeader (m, fonts, BreathMenu::icoPreset, col::accent, "Presets", proc.presetName);
            const auto& fp = BreathProcessor::factoryPresets();
            for (int i = 0; i < (int) fp.size(); ++i)
                m.addItem (i + 1, fp[(size_t) i].name, true, proc.currentPreset.load() == i && ! proc.presetDirty.load());
            m.addSeparator();
            m.addItem (900, "Save preset...");
            m.addItem (901, "Load preset...");
            m.showMenuAsync (PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (pill().toNearestInt())), [this] (int r)
            {
                if (r >= 1 && r < 900) proc.loadFactoryPreset (r - 1);
                else if (r == 900) savePreset();
                else if (r == 901) loadPreset();
                repaint();
            });
        }
        return;
    }
    if (powerRect().contains (p)) { toggleParam ("power"); return; }
    if (linkRect().expanded (6.0f * sc()).contains (p)) { toggleParam ("link"); return; }
}

void BreathEditor::prevNextPreset (int dir)
{
    const int n = (int) BreathProcessor::factoryPresets().size();
    const int cur = proc.currentPreset.load();
    proc.loadFactoryPreset (((cur < 0 ? 0 : cur) + dir + n) % n);
    repaint();
}

static File presetFolder()
{
    auto f = File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("Nine Hands DSP").getChildFile ("Breath");
    f.createDirectory();
    return f;
}

void BreathEditor::savePreset()
{
    chooser = std::make_unique<FileChooser> ("Save Breath preset", presetFolder().getChildFile (proc.presetName + ".breath"), "*.breath");
    chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting,
                          [this] (const FileChooser& fc)
    {
        auto f = fc.getResult();
        if (f == File()) return;
        f = f.withFileExtension ("breath");
        if (auto xml = proc.savePresetTree().createXml()) xml->writeTo (f);
        proc.presetName = f.getFileNameWithoutExtension();
        proc.presetDirty = false; proc.currentPreset = -1;
        repaint();
    });
}

void BreathEditor::loadPreset()
{
    chooser = std::make_unique<FileChooser> ("Load Breath preset", presetFolder(), "*.breath");
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
    {
        const auto f = fc.getResult();
        if (! f.existsAsFile()) return;
        if (auto xml = XmlDocument::parse (f))
            proc.loadPresetTree (ValueTree::fromXml (*xml), f.getFileNameWithoutExtension());
        repaint();
    });
}

void BreathEditor::showStatus (const String& s) { status = s; statusTime = nowS(); }

// ------------------------------------------------------------------ menus (toujours ouverts là où on clique)
PopupMenu::Options BreathEditor::menuAt() const { return PopupMenu::Options().withMousePosition(); }

void BreathEditor::showParamMidiMenu (RangedAudioParameter* p, const String& title)
{
    if (p == nullptr) return;
    const int pi = proc.paramIndexOf (p->paramID);
    if (pi < 0) return;
    const int cc = proc.ccForParam (pi);
    PopupMenu m; m.setLookAndFeel (&menuLnf);
    BreathMenu::addHeader (m, fonts, BreathMenu::icoMidi, col::accent, title, cc >= 0 ? "MIDI CC " + String (cc) : String ("No MIDI CC"));
    m.addItem (1, "MIDI Learn", true, proc.learnParam.load() == pi);
    if (cc >= 0) m.addItem (2, "Clear MIDI");
    if (proc.learnParam.load() >= 0) m.addItem (3, "Cancel MIDI learn");
    m.showMenuAsync (menuAt(), [this, pi] (int r)
    {
        if (r == 1) proc.learnParam = pi;
        else if (r == 2) proc.clearMidiFor (pi);
        else if (r == 3) proc.learnParam = -1;
    });
}

void BreathEditor::showMainMenu()
{
    PopupMenu m; m.setLookAndFeel (&menuLnf);
    BreathMenu::addHeader (m, fonts, BreathMenu::icoEq, col::accent, "Breath", "Dynamic air processor");
    PopupMenu pres, os, midi, size, gl;
    const auto& fp = BreathProcessor::factoryPresets();
    for (int i = 0; i < (int) fp.size(); ++i) pres.addItem (1 + i, fp[(size_t) i].name, true, proc.currentPreset.load() == i && ! proc.presetDirty.load());
    pres.addSeparator();
    pres.addItem (90, "Save preset...");
    pres.addItem (91, "Load preset...");
    const double fs = jmax (1.0, proc.currentRate.load());
    for (int i = 0; i < 3; ++i)
        os.addItem (110 + i, String (BreathProcessor::osFactor (i)) + "x   (" + String (1000.0 * proc.latencyFor (i) / fs, 2) + " ms)", true, (int) proc.prm.quality->load() == i);
    midi.addItem (160, "Right-click a knob or button to learn", false, false);
    if (proc.learnParam.load() >= 0) midi.addItem (161, "Cancel MIDI learn");
    midi.addItem (162, "Clear all MIDI");
    static const char* sz[3] = { "60 %", "75 %", "100 %" };
    const int defSz = nhsize::defaultIndex ("Breath", 3);
    const int cur = nhsize::openIndex ("Breath", proc.uiSizeIdx.load(), 3);
    PopupMenu defSizes;
    for (int i = 0; i < 3; ++i)
    {
        size.addItem (170 + i, String (sz[i]) + (i == defSz ? "  (default)" : ""), true, cur == i);
        defSizes.addItem (nhsize::idDefault + i, sz[i], true, i == defSz);
    }
    size.addSeparator();
    size.addSubMenu ("Default size", defSizes);
    for (int i = 0; i < 4; ++i) gl.addItem (180 + i, String ((i + 1) * 25) + " %", true, proc.glowIdx.load() == i);
    m.addSubMenu ("Presets", pres);
    m.addItem (140, "Link Mid Air and High Air", true, proc.prm.link->load() > 0.5f);
    m.addItem (141, "Stereo link", true, proc.prm.stereoLink->load() > 0.5f);
    m.addSubMenu ("Oversampling", os);
    m.addSeparator();
    m.addSubMenu ("MIDI", midi);
    m.addSubMenu ("Plugin size", size);
    m.addSubMenu ("Glow intensity", gl);
    m.showMenuAsync (menuAt(), [this] (int r)
    {
        if (r >= 1 && r < 90) proc.loadFactoryPreset (r - 1);
        else if (r == 90) savePreset();
        else if (r == 91) loadPreset();
        else if (r >= 110 && r < 113) proc.setParam ("quality", (float) (r - 110));
        else if (r == 140) toggleParam ("link");
        else if (r == 141) toggleParam ("stereoLink");
        else if (r == 161) proc.learnParam = -1;
        else if (r == 162) for (auto& x : proc.ccMap) x = -1;
        else if (r >= 170 && r < 173) { proc.uiSizeIdx = r - 170; setScaleIndex (r - 170); }
        else if (r >= nhsize::idDefault && r < nhsize::idDefault + 3) { nhsize::setDefaultIndex ("Breath", r - nhsize::idDefault); proc.uiSizeIdx = -1; setScaleIndex (r - nhsize::idDefault); }
        else if (r >= 180 && r < 184) proc.glowIdx = r - 180;
        repaint();
    });
}

// ------------------------------------------------------------------ anti-gel v2
void BreathEditor::useSoftwareRenderer()
{
    auto* peer = getPeer();
    if ((void*) peer != lastPeer) { lastPeer = (void*) peer; repaint(); }
    lastRendererCheck = nowS();
   #if JUCE_WINDOWS
    if (peer != nullptr)
    {
        int sw = peer->getAvailableRenderingEngines().indexOf ("Software Renderer");
        if (sw < 0) sw = 0;
        if (peer->getCurrentRenderingEngine() != sw) peer->setCurrentRenderingEngine (sw);
    }
   #endif
}

void BreathEditor::trackHostWindow()
{
    if (auto* peer = getPeer())
    {
        void* handle = peer->getNativeHandle();
        if (handle != nullptr && ! hostLock.isAttachedTo (handle))
        {
            Component::SafePointer<Component> top (&peer->getComponent());
            hostLock.attach (handle, [top] { return top != nullptr ? top->getWidth() : 0; });
            hostLock.setMinimumSize (kW, kH);
            hostLock.setMaximumSize (kMaxW, kMaxH);
            hostLock.enforceNow();
        }
        if (getWidth() < kW - 2) hostLock.enforceNow();
    }
    else hostLock.detach();
}

void BreathEditor::parentHierarchyChanged() { useSoftwareRenderer(); trackHostWindow(); }
void BreathEditor::visibilityChanged()      { useSoftwareRenderer(); if (isShowing()) repaint(); }

void BreathEditor::askRepaint (Rectangle<int> r)
{
    if (pendingSince <= 0.0) pendingSince = nowS();
    repaint (r);
}

// ------------------------------------------------------------------ 30 Hz
void BreathEditor::timerCallback()
{
    const double t = nowS();
    if ((void*) getPeer() != lastPeer || t - lastRendererCheck > 1.0) { useSoftwareRenderer(); trackHostWindow(); }
    if (pendingSince > 0.0 && t - pendingSince > 1.5 && isShowing())                 // chien de garde
    {
        lastPeer = nullptr; useSoftwareRenderer(); repaint(); pendingSince = 0.0;
    }

    // fond : reconstruit quelques images après le dernier redimensionnement, ou si l'échelle de l'écran change
    if (resizeSettle > 0 && --resizeSettle == 0) rebuildBackground();
    if (t - lastScaleCheck > 0.25)
    {
        lastScaleCheck = t;
        const float k = jmax (1.0f, Component::getApproximateScaleFactorForComponent (this));
        if (std::abs (k - bgScale) > 0.01f && resizeSettle == 0) rebuildBackground();
    }

    // changements de réglages (souris, automation, MIDI) -> ligne d'état
    auto& params = proc.getParameters();
    bool captions = false;
    const String nhStatus0 = status; const double nhStatusT0 = statusTime; const bool nhDirty0 = proc.presetDirty.load(); int nhChanged = 0;
    for (int i = 0; i < params.size() && i < (int) lastVals.size(); ++i)
    {
        const float v = params[i]->getValue();
        if (std::abs (v - lastVals[(size_t) i]) > 1.0e-5f)
        {
            lastVals[(size_t) i] = v; ++nhChanged;
            auto* rp = dynamic_cast<RangedAudioParameter*> (params[i]);
            if (rp == nullptr) continue;
            const String id = rp->paramID;
            String txt = rp->getName (40).toUpperCase() + "  ";
            if (dynamic_cast<AudioParameterBool*> (rp) != nullptr) txt << (v > 0.5f ? "ON" : "OFF");
            else if (id == "trim") txt << dbStr (rp->convertFrom0to1 (v));
            else if (id == "quality") txt << rp->getCurrentValueAsText();
            else txt << pcStr (rp->convertFrom0to1 (v));
            if (id == "power") txt = v > 0.5f ? "BREATH ON" : "BREATH BYPASSED";
            if ((id == "midAir" || id == "highAir") && proc.prm.link->load() > 0.5f)
                txt = "MID " + pcStr (proc.prm.midAir->load()) + "  " + String::charToString (0xB7) + "  HIGH " + pcStr (proc.prm.highAir->load()) + "  LINKED";
            showStatus (txt);
            captions = true;
            if (id != "power") proc.presetDirty = true;
        }
    }
    if (nhChanged > 2)   // changement de preset (flèches, menu, A / B, MIDI) : le nom du preset, pas un réglage, ni étoile « modifié »
    {
        proc.presetDirty = nhDirty0;
        if (nowS () - nhStatusT0 < 0.15) { status = nhStatus0; statusTime = nhStatusT0; }   // message voulu juste avant (A / B…)
        else statusTime = -10.0;
    }
    if (captions)
    {
        const float s = sc();
        askRepaint (Rectangle<float> (0, 470 * s, (float) getWidth(), 50 * s).toNearestInt());
        askRepaint (Rectangle<float> (600 * s, 14 * s, 140 * s, 26 * s).toNearestInt());
    }
    if (proc.glowIdx.load() != lastGlow) { lastGlow = proc.glowIdx.load(); askRepaint (getLocalBounds()); }

    // MIDI Learn
    const int lp = proc.learnParam.load();
    if (lp >= 0) showStatus ("MIDI LEARN  " + proc.getParameters()[lp]->getName (40));
    const int ll = proc.lastLearnedCc.exchange (-1);
    if (ll >= 0)
    {
        const int pi = proc.ccMap[ll].load();
        if (pi >= 0) showStatus ("CC " + String (ll) + "  " + proc.getParameters()[pi]->getName (40));
    }

    // fondus : ligne d'état, interrupteur, LINK
    const float target = (t - statusTime < 2.5) ? 1.0f : 0.0f;
    const float na = target > statusAlpha ? jmin (target, statusAlpha + 0.28f) : jmax (target, statusAlpha - 0.11f);
    if (std::abs (na - statusAlpha) > 0.001f || (na > 0.0f && status != lastStatusDrawn)) { statusAlpha = na; lastStatusDrawn = status; askRepaint (pill().expanded (4).toNearestInt()); }
    const bool pw = proc.prm.power->load() > 0.5f;
    const float pg = pw ? jmin (1.0f, powerGlow + 0.45f) : jmax (0.0f, powerGlow - 0.28f);
    if (std::abs (pg - powerGlow) > 0.001f) { powerGlow = pg; askRepaint (powerRect().expanded (4).toNearestInt()); }
    const bool lk = proc.prm.link->load() > 0.5f;
    const float lg = lk ? jmin (1.0f, linkGlow + 0.45f) : jmax (0.0f, linkGlow - 0.28f);
    if (std::abs (lg - linkGlow) > 0.001f) { linkGlow = lg; askRepaint (linkRect().expanded (4).toNearestInt()); }

    // souffle : air ajouté en ce moment (dB, rapporté à +12 dB)
    midKnob.activity  = jlimit (0.0f, 1.0f, proc.midBoost.load() / 12.0f);
    highKnob.activity = jlimit (0.0f, 1.0f, proc.highBoost.load() / 12.0f);
    for (auto* k : { &midKnob, &highKnob, &trimKnob }) k->tick();
    meter.tick();
    screen.tick();
}
