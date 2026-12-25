#include "PluginEditor.h"
#include "NineHandsStatusText.h"
#include "BinaryData.h"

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

namespace
{
    double nowS() { return Time::getMillisecondCounterHiRes() * 0.001; }
    String dbStr (double d) { return (d > 0.0049 ? "+" : "") + String (d, 1) + " dB"; }
    String pcStr (float v) { return String ((int) std::round (v)) + " %"; }

    // texte centré sur l'encre, réduit (jusqu'à 60 %) s'il dépasse la largeur disponible
    void drawFitted (Graphics& g, const String& t, const Font& base, float size, float tracking, Point<float> c, float maxW, Colour col)
    {
        GlyphArrangement ga; ga.addLineOfText (base.withPointHeight (size), t, 0.0f, 0.0f);
        const float w = ga.getBoundingBox (0, -1, true).getWidth() + tracking * (float) jmax (0, t.length() - 1);
        const float k = w > maxW ? jmax (0.6f, maxW / w) : 1.0f;
        BreathSkin::drawInkCentredBoth (g, t, base, size * k, tracking * k, c, col);
    }
}

//==============================================================================
//  Potard : pile Knobsmith (couronne, centre : tournent ; reflet : fixe) + repère vectoriel qui tourne
//  + jauge à dégradé le long de la courbe. Aucun flou de mouvement.
//==============================================================================
Knob::Knob (BreathEditor& e, const BreathSkin::KnobGeom& g, bool bip, int set)
    : geom (g), ed (e), bipolar (bip), spriteSet (set) {}

void Knob::attach (RangedAudioParameter* p)
{
    param = p;
    att = std::make_unique<ParameterAttachment> (*p, [this] (float v) { norm = param->convertTo0to1 (v); repaint(); });
    att->sendInitialUpdate();
    shownRot = rotation();
}

float Knob::value() const { return param != nullptr ? param->convertFrom0to1 (norm) : 0.0f; }
float Knob::rotation() const { return BreathSkin::airRotation (norm); }   // TRIM -12..0 dB : même course que les AIR

String Knob::valueText() const
{
    const float v = value();
    if (! bipolar) return String (roundToInt (v)) + "%";
    if (std::abs (v) < 0.05f) return "0 dB";
    const bool whole = std::abs (v - std::round (v)) < 0.05f;
    return (v > 0 ? "+" : "-") + String (std::abs (v), whole ? 0 : 1) + " dB";
}

void Knob::placeIn (float s)
{
    setBounds (Rectangle<float> (geom.centre.x - geom.zoneR, geom.centre.y - geom.zoneR, geom.zoneR * 2.0f, geom.zoneR * 2.0f)
                   .transformedBy (AffineTransform::scale (s)).toNearestInt());
}

bool Knob::hitTest (int x, int y)
{
    const float s = ed.sc();
    const auto c = geom.centre * s - getPosition().toFloat();
    return c.getDistanceFrom ({ (float) x, (float) y }) <= geom.zoneR * s;
}

void Knob::tick()
{
    // pas de flou de mouvement (règle NINE HANDS, déc. 2026) : on redessine seulement si l'angle change
    const float r = rotation();
    if (std::abs (r - shownRot) > 1.0e-5f) { shownRot = r; repaint(); }

    // calques réduits une fois à leur taille réelle à l'écran (la rotation se fait ensuite à 1:1, net)
    const float k = ed.deviceScale();
    const int px = jmax (8, roundToInt (geom.bodySize * ed.sc() * k));
    if (px != spritePx)
    {
        spritePx = px;
        const Image* src = spriteSet == 0 ? ed.knobBig : ed.knobTrim;
        sprites = { ed.fit (src[0], px, px), ed.fit (src[1], px, px), ed.fit (src[2], px, px) };
        repaint();
    }
}

void Knob::paint (Graphics& g)
{
    if (! sprites.couronne.isValid()) return;
    const float s = ed.sc();
    g.addTransform (AffineTransform::scale (s).translated (-(float) getX(), -(float) getY()));   // repère design
    g.setOpacity (1.0f);
    g.setImageResamplingQuality (Graphics::highResamplingQuality);
    const auto& k = geom;
    const auto rot = AffineTransform::rotation (shownRot, k.centre.x, k.centre.y);
    auto place = [&] (const Image& img, bool rotates)
    {
        auto t = AffineTransform::scale (k.bodySize / (float) img.getWidth(), k.bodySize / (float) img.getHeight())
                     .translated (k.centre.x - k.bodySize * 0.5f, k.centre.y - k.bodySize * 0.5f);
        g.drawImageTransformed (img, rotates ? t.followedBy (rot) : t, false);
    };
    place (sprites.couronne, true);
    place (sprites.centre, true);
    place (sprites.reflet, false);                                                 // FIXE : éclairage en haut à gauche

    // rond repère (tourne avec la couronne et le centre), net
    {
        const Colour ic = BreathSkin::gaugeRamp (norm);
        const Point<float> pc (k.centre.x, k.centre.y - k.indDist);
        const float d = k.indOuter + k.indHole;
        Path ring; ring.addEllipse (pc.x - d * 0.5f, pc.y - d * 0.5f, d, d);
        ring.applyTransform (rot);
        g.setColour (ic);
        g.strokePath (ring, PathStrokeType (k.indOuter - k.indHole));
    }

    // jauge (dégradé calculé le long de la courbe)
    BreathSkin::drawAirGauge (g, k, norm);                                        // TRIM : arc de -12 dB (7 h 30) à 0 dB (4 h 30)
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
    const float v = jlimit (0.0f, 1.0f, dragStart - (float) e.getDistanceFromDragStartY() * k / jmax (0.6f, ed.sc() * 2.0f));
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
//  Écran « air » animé (contenu dessiné sur le verre du châssis)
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
    // le verre sombre et son reflet sont dans le châssis : l'écran ne dessine que son contenu
    const float s = (float) getWidth() / 568.0f, gl = ed.glow();
    Path clip; clip.addRoundedRectangle (getLocalBounds().toFloat(), 12.0f * s);
    g.reduceClipRegion (clip);
    g.addTransform (AffineTransform::translation (0.0f, ((float) getHeight() - 268.0f * s) * 0.5f));
    const auto b = Rectangle<float> (0.0f, 0.0f, (float) getWidth(), 268.0f * s);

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

    // arcs intérieurs : air ajouté (MID, HIGH), de 0 à +24 dB
    auto inner = [&] (float r, float v, Colour c, const String& name)
    {
        Path t; t.addCentredArc (cc.x, cc.y, r, r, 0.0f, -span, span, true);
        g.setColour (Colour (0xff171d25));
        g.strokePath (t, PathStrokeType (3.2f * s, PathStrokeType::curved, PathStrokeType::rounded));
        const float f = jlimit (0.0f, 1.0f, v / 24.0f);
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

}

//==============================================================================
//  Fenêtre
//==============================================================================
static Image img (const char* d, int n) { return ImageCache::getFromMemory (d, n); }

BreathEditor::BreathEditor (BreathProcessor& p)
    : AudioProcessorEditor (p), proc (p),
      midKnob (*this, BreathSkin::kMidAir, false, 0), highKnob (*this, BreathSkin::kHighAir, false, 0),
      trimKnob (*this, BreathSkin::kTrim, true, 1), screen (*this)
{
    fonts.reg  = Typeface::createSystemTypefaceFor (BinaryData::PoppinsRegular_ttf, BinaryData::PoppinsRegular_ttfSize);
    fonts.med  = Typeface::createSystemTypefaceFor (BinaryData::PoppinsMedium_ttf, BinaryData::PoppinsMedium_ttfSize);
    fonts.bold = Typeface::createSystemTypefaceFor (BinaryData::PoppinsBold_ttf, BinaryData::PoppinsBold_ttfSize);
    mono       = Typeface::createSystemTypefaceFor (BinaryData::IBMPlexMonoSemiBold_ttf, BinaryData::IBMPlexMonoSemiBold_ttfSize);
    menuLnf.f = fonts;

    using namespace BinaryData;
    chassis2x = img (chassis_2x_png, chassis_2x_pngSize);
    vuOverlay = img (vu_slot_overlay_2x_png, vu_slot_overlay_2x_pngSize);
    ledOff    = img (led_off_2x_png, led_off_2x_pngSize);
    ledOn     = img (led_on_2x_png, led_on_2x_pngSize);
    frames    = img (button_frames_2x_png, button_frames_2x_pngSize);
    knobBig[0]  = img (knob_big_2x_couronne_png, knob_big_2x_couronne_pngSize);
    knobBig[1]  = img (knob_big_2x_centre_png, knob_big_2x_centre_pngSize);
    knobBig[2]  = img (knob_big_2x_reflet_png, knob_big_2x_reflet_pngSize);
    knobTrim[0] = img (knob_trim_2x_couronne_png, knob_trim_2x_couronne_pngSize);
    knobTrim[1] = img (knob_trim_2x_centre_png, knob_trim_2x_centre_pngSize);
    knobTrim[2] = img (knob_trim_2x_reflet_png, knob_trim_2x_reflet_pngSize);

    setOpaque (true);
    addAndMakeVisible (screen);
    auto& ap = proc.apvts;
    midKnob.attach (ap.getParameter ("midAir"));
    highKnob.attach (ap.getParameter ("highAir"));
    trimKnob.attach (ap.getParameter ("trim"));
    for (auto* k : { &midKnob, &highKnob, &trimKnob }) addAndMakeVisible (k);

    // boutons à ressort (POWER, LINK, 2X)
    auto makeBtn = [this] (std::unique_ptr<Drawable> icon, Point<float> c)
    {
        auto b = std::make_unique<BreathSkin::SkinButton> (frames, std::move (icon), c);
        b->setFrameScale (2.0f);
        addAndMakeVisible (*b);
        return b;
    };
    powerBtn = makeBtn (Drawable::createFromImageData (icon_power_svg, icon_power_svgSize), { 2205.0f, 90.0f });
    linkBtn  = makeBtn (Drawable::createFromImageData (icon_link_svg, icon_link_svgSize), { 926.25f, 1368.0f });
    osBtn    = makeBtn (nullptr, { 2083.75f, 1603.13f });
    osBtn->labelFace = fonts.med;
    osBtn->label = osLabel();
    osBtn->setState ((int) proc.prm.quality->load() > 0, false);
    powerBtn->setState (proc.prm.power->load() > 0.5f, false);
    linkBtn->setState (proc.prm.link->load() > 0.5f, false);
    powerBtn->onToggle = [this] (bool) { toggleParam ("power"); };
    linkBtn->onToggle  = [this] (bool) { toggleParam ("link"); };
    osBtn->onToggle    = [this] (bool)                                   // OFF (gris) -> 2X (bleu) -> 4X (bleu) -> OFF
    {
        proc.setParam ("quality", (float) (((int) proc.prm.quality->load() + 1) % 3));
    };
    powerBtn->onRightClick = [this] { showParamMidiMenu (proc.apvts.getParameter ("power"), "Power"); };
    linkBtn->onRightClick  = [this] { showParamMidiMenu (proc.apvts.getParameter ("link"), "Link"); };
    osBtn->onRightClick    = [this] { showMainMenu(); };

    setResizable (true, true);
    setResizeLimits (kW, kH, kMaxW, kMaxH);
    getConstrainer()->setFixedAspectRatio ((double) kDW / kDH);
    setScaleIndex (nhsize::openIndex ("Breath", proc.uiSizeIdx.load(), 3));

    for (auto* prm : proc.getParameters()) lastVals.push_back (prm->getValue());
    lastSerial = proc.presetSerial.load();
    rebuildBackground();
    for (auto* k : { &midKnob, &highKnob, &trimKnob }) k->tick();
    startTimerHz (30);
}

BreathEditor::~BreathEditor() { PopupMenu::dismissAllActiveMenus(); stopTimer(); hostLock.detach(); }

Font BreathEditor::font (int w, float h) const
{
    if (w == 3) return fnt (mono, h);
    return fnt (w == 0 ? fonts.reg : w == 1 ? fonts.med : fonts.bold, h);
}

int BreathEditor::scaleWidth (int idx)
{
    static const int ws[3] = { kW, 881, 1175 };
    return ws[jlimit (0, 2, idx)];
}

void BreathEditor::setScaleIndex (int idx)
{
    const int w = scaleWidth (idx);
    setSize (w, roundToInt ((float) w * kDH / kDW));
}

Rectangle<int> BreathEditor::toPx (Rectangle<float> d) const { return d.transformedBy (AffineTransform::scale (sc())).getSmallestIntegerContainer(); }

void BreathEditor::resized()
{
    const float s = sc();
    for (auto* k : { &midKnob, &highKnob, &trimKnob }) k->placeIn (s);
    screen.setBounds (toPx (zone::screen.reduced (6.0f)));
    auto place = [s] (Component* c, Point<float> centre)
    { if (c != nullptr) c->setBounds (Rectangle<float> (centre.x - 90.0f, centre.y - 57.5f, 180.0f, 115.0f).transformedBy (AffineTransform::scale (s)).toNearestInt()); };
    place (powerBtn.get(), { 2205.0f, 90.0f });
    place (linkBtn.get(),  { 926.25f, 1368.0f });
    place (osBtn.get(),    { 2083.75f, 1603.13f });
    hostLock.setMinimumSize (kW, kH);
    resizeSettle = 3;                                   // fond reconstruit par le timer, jamais dans paint
}

// réduction de qualité : par moitiés successives puis à la taille exacte (pas de crénelage)
Image BreathEditor::fit (const Image& src, int w, int h) const
{
    if (! src.isValid() || w <= 0 || h <= 0) return {};
    Image im = src;
    while (im.getWidth() >= w * 2 && im.getHeight() >= h * 2)
        im = im.rescaled (im.getWidth() / 2, im.getHeight() / 2, Graphics::highResamplingQuality);
    return im.getWidth() == w && im.getHeight() == h ? im : im.rescaled (w, h, Graphics::highResamplingQuality);
}

float BreathEditor::deviceScale() const
{
    if (renderScale > 0.0f) return renderScale;
    // échelle réelle du contexte de dessin (DPI Windows / Retina), relevée dans paint() : sinon les calques
    // seraient agrandis à l'affichage (bords des potards et du châssis pixelisés)
    return jmax (1.0f, paintScale > 0.0f ? paintScale : Component::getApproximateScaleFactorForComponent (this));
}

void BreathEditor::rebuildBackground()
{
    if (getWidth() <= 0 || getHeight() <= 0) return;
    const float k = deviceScale();
    bg = fit (chassis2x, (int) std::ceil (getWidth() * k), (int) std::ceil (getHeight() * k));
    bgScale = k;

    // petites pièces @2x réduites une fois à leur taille réelle (dessinées ensuite à 1:1, bords nets)
    const float pk = sc() * k;
    auto px = [pk] (float designPx) { return jmax (2, roundToInt (designPx * pk)); };
    std::vector<Image> fr;
    for (int i = 0; i < 9; ++i)
        fr.push_back (fit (frames.getClippedImage ({ i * 360, 0, 360, 230 }), px (180.0f), px (115.0f)));
    for (auto* b : { powerBtn.get(), linkBtn.get(), osBtn.get() }) if (b != nullptr) b->setFrameCache (fr);
    ledOffFit = fit (ledOff, px (31.2f), px (31.2f));
    ledOnFit  = fit (ledOn,  px (31.2f), px (31.2f));
    vuFit     = fit (vuOverlay, px (46.0f), px (784.0f));
    repaint();
}

// ------------------------------------------------------------------ barre de presets (écran du haut)
Rectangle<float> BreathEditor::pillPrev() const { return { zone::presets.getX(), zone::presets.getY(), 90.0f, zone::presets.getHeight() }; }
Rectangle<float> BreathEditor::pillNext() const { return { zone::presets.getRight() - 90.0f, zone::presets.getY(), 90.0f, zone::presets.getHeight() }; }

String BreathEditor::peakText() const { return maxPeak <= -89.0f ? String ("-inf") : String (maxPeak, 1); }
String BreathEditor::rmsText() const  { const float r = jmax (rmsDb[0], rmsDb[1]); return r <= -89.0f ? String ("-inf") : String (r, 1); }

void BreathEditor::paint (Graphics& g)
{
    lastPaint = nowS(); pendingSince = 0;
    paintScale = g.getInternalContext().getPhysicalPixelScaleFactor();   // relevé seulement : le timer reconstruit
    const float s = sc();
    g.fillAll (Colour (0xfff1f1f2));
    g.setOpacity (1.0f);
    if (bg.isValid()) g.drawImage (bg, getLocalBounds().toFloat());

    Graphics::ScopedSaveState ss (g);
    g.addTransform (AffineTransform::scale (s));                         // repère design (2350 x 1800)
    g.setImageResamplingQuality (Graphics::highResamplingQuality);
    const Font med { FontOptions (fonts.med) };

    // VU (RMS par canal) et LED CLIP
    g.setOpacity (1.0f);
    BreathSkin::drawVuBar (g, 1936.5f, { 1930.0f, 298.0f }, vuFit.isValid() ? vuFit : vuOverlay, shownRms[0]);
    BreathSkin::drawVuBar (g, 2197.0f, { 2190.5f, 298.0f }, vuFit.isValid() ? vuFit : vuOverlay, shownRms[1]);
    if (ledShown)
    {
        Graphics::ScopedSaveState s2 (g);
        ColourGradient h (col::red.withAlpha (0.30f * glow()), 2083.75f, 382.0f, col::red.withAlpha (0.0f), 2083.75f + 34.0f, 382.0f, true);
        g.setGradientFill (h);
        g.fillEllipse (2083.75f - 34.0f, 382.0f - 34.0f, 68.0f, 68.0f);
    }
    g.setOpacity (1.0f);
    BreathSkin::drawLed (g, ledOffFit.isValid() ? ledOffFit : ledOff, ledShown, ledOnFit.isValid() ? ledOnFit : ledOn);

    // valeurs (Poppins Medium 30 px, centrées sur l'encre)
    BreathSkin::drawInkCentredText (g, midKnob.valueText(),  med, 30.0f, 0.9f, 572.5f,   1642.0f, col::accent);
    BreathSkin::drawInkCentredText (g, highKnob.valueText(), med, 30.0f, 0.9f, 1280.0f,  1642.0f, col::accent);
    BreathSkin::drawInkCentredText (g, trimKnob.valueText(), med, 30.0f, 0.9f, 2083.75f, 1457.0f, col::accent);
    BreathSkin::drawInkCentredText (g, shownPeak,    med, 30.0f, 0.0f, 2083.75f, 511.85f, col::red);
    BreathSkin::drawInkCentredText (g, shownRmsText, med, 30.0f, 0.0f, 2083.75f, 623.54f, col::red);

    // barre de presets / ligne d'état (jamais les deux en même temps)
    {
        const auto z = zone::presets;
        const Point<float> c (z.getCentreX(), z.getCentreY() + 1.0f);
        for (int side = 0; side < 2; ++side)
        {
            const float cx = side == 0 ? z.getX() + 46.0f : z.getRight() - 46.0f, cy = z.getCentreY(), h = 11.0f;
            Path t;
            if (side == 0) t.addTriangle (cx + h * 0.7f, cy - h, cx + h * 0.7f, cy + h, cx - h * 0.9f, cy);
            else           t.addTriangle (cx - h * 0.7f, cy - h, cx - h * 0.7f, cy + h, cx + h * 0.9f, cy);
            g.setColour (hoverZone == side + 1 ? col::accent : col::grey);
            g.fillPath (t);
        }
        // entre les flèches, toujours affichées : la ligne d'état ou le nom du preset
        if (statusShown) drawFitted (g, status, med, 30.0f, 0.6f, c, z.getWidth() - 150.0f, col::accent);
        else             drawFitted (g, proc.presetName + (proc.presetDirty.load() ? " *" : ""), med, 30.0f, 0.6f, c, z.getWidth() - 200.0f, col::greyDark);
    }
}

void BreathEditor::mouseMove (const MouseEvent& e)
{
    const auto p = e.position / sc();
    const int z = pillPrev().contains (p) ? 1 : pillNext().contains (p) ? 2 : 0;
    if (z != hoverZone) { hoverZone = z; askRepaint (toPx (zone::presets.expanded (4.0f))); }
}

void BreathEditor::mouseExit (const MouseEvent&)
{
    if (hoverZone != 0) { hoverZone = 0; askRepaint (toPx (zone::presets.expanded (4.0f))); }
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
    const auto p = e.position / sc();
    if (e.mods.isPopupMenu()) { showMainMenu(); return; }
    if (zone::vu.contains (p))                                           // remise à zéro de PEAK et de CLIP
    {
        maxPeak = -90.0f; clipTime = -10.0;
        return;
    }
    if (zone::presets.contains (p))
    {
        statusTime = -10.0;                                              // la ligne d'état ne bloque pas les clics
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
            m.addItem (900, "Save Preset...");
            m.addItem (901, "Load Preset...");
            m.showMenuAsync (NineHandsWindow::centredOn (m, menuLnf, localAreaToGlobal (toPx (zone::presets))), [this, alive = Component::SafePointer<Component> (this)] (int r)
            {
                if (alive == nullptr) return;
                if (r >= 1 && r < 900) proc.loadFactoryPreset (r - 1);
                else if (r == 900) savePreset();
                else if (r == 901) loadPreset();
                repaint();
            });
        }
    }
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
        f = NineHandsSettings::withExtension (f, "breath");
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
    if (proc.learnParam.load() >= 0) m.addItem (3, "Cancel MIDI Learn");
    m.showMenuAsync (menuAt(), [this, pi, alive = Component::SafePointer<Component> (this)] (int r)
    {
        if (alive == nullptr) return;
        if (r == 1) proc.learnParam = pi;
        else if (r == 2) proc.clearMidiFor (pi);
        else if (r == 3) proc.learnParam = -1;
    });
}

void BreathEditor::showMainMenu()
{
    PopupMenu m; m.setLookAndFeel (&menuLnf);
    BreathMenu::addHeader (m, fonts, BreathMenu::icoEq, col::accent, "Breath", "Dynamic Air Processor");
    PopupMenu pres, os, midi, size, gl;
    const auto& fp = BreathProcessor::factoryPresets();
    for (int i = 0; i < (int) fp.size(); ++i) pres.addItem (1 + i, fp[(size_t) i].name, true, proc.currentPreset.load() == i && ! proc.presetDirty.load());
    pres.addSeparator();
    pres.addItem (90, "Save Preset...");
    pres.addItem (91, "Load Preset...");
    const double fs = jmax (1.0, proc.currentRate.load());
    for (int i = 0; i < 3; ++i)
        os.addItem (110 + i, (i == 0 ? String ("Off") : String (BreathProcessor::osFactor (i)) + "x") + "   (" + String (1000.0 * proc.latencyFor (i) / fs, 2) + " ms)", true, (int) proc.prm.quality->load() == i);
    midi.addItem (160, "Right-click a knob or button to learn", false, false);
    if (proc.learnParam.load() >= 0) midi.addItem (161, "Cancel MIDI Learn");
    midi.addItem (162, "Clear All MIDI");
    static const char* sz[3] = { "60 %", "75 %", "100 %" };
    const int defSz = nhsize::defaultIndex ("Breath", 3);
    const int cur = nhsize::openIndex ("Breath", proc.uiSizeIdx.load(), 3);
    PopupMenu defSizes;
    for (int i = 0; i < 3; ++i)
    {
        size.addItem (170 + i, String (sz[i]) + (i == defSz ? "  (Default)" : ""), true, cur == i);
        defSizes.addItem (nhsize::idDefault + i, sz[i], true, i == defSz);
    }
    size.addSeparator();
    size.addSubMenu ("Default Size", defSizes);
    for (int i = 0; i < 4; ++i) gl.addItem (180 + i, String ((i + 1) * 25) + " %", true, proc.glowIdx.load() == i);
    m.addSubMenu ("Presets", pres);
    m.addItem (140, "Link Mid Air And High Air", true, proc.prm.link->load() > 0.5f);
    m.addItem (141, "Stereo Link", true, proc.prm.stereoLink->load() > 0.5f);
    m.addSubMenu ("Oversampling", os);
    m.addSeparator();
    m.addSubMenu ("MIDI", midi);
    m.addSubMenu ("Plugin Size", size);
    m.addSubMenu ("Glow Intensity", gl);
    m.showMenuAsync (menuAt(), [this, alive = Component::SafePointer<Component> (this)] (int r)
    {
        if (alive == nullptr) return;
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

// ------------------------------------------------------------------ vu-mètres (anti-scintillement : la dernière valeur reste tant qu'aucun bloc n'arrive)
void BreathEditor::tickMeters()
{
    auto& p = proc;
    const double t = nowS();
    for (int c = 0; c < 2; ++c)
    {
        const float pk = nhTakeLevel (p.outPeak[c]);
        const int cnt = p.outMsCount[c].exchange (0);
        const float ms = p.outMs[c].exchange (0.0f);
        const float pkDb = (float) Decibels::gainToDecibels (pk, -90.0f);
        if (cnt > 0)
        {
            const float r = jmax (-90.0f, (float) (10.0 * std::log10 (ms / (double) cnt + 1e-12)));
            rmsDb[c] = rmsDb[c] + (r - rmsDb[c]) * 0.22f;              // intégration ~ 300 ms
        }
        if (pkDb > maxPeak) maxPeak = pkDb;
    }
    if (p.clipped.exchange (false)) clipTime = t;
    const bool led = t - clipTime < 1.5;
    if (led != ledShown) { ledShown = led; askRepaint (toPx ({ 2040.0f, 340.0f, 88.0f, 84.0f })); }
    for (int c = 0; c < 2; ++c)
        if (std::abs (rmsDb[c] - shownRms[c]) > 0.05f)
        {
            shownRms[c] = rmsDb[c];
            askRepaint (toPx ({ c == 0 ? 1928.0f : 2188.0f, 296.0f, 52.0f, 788.0f }));
        }
    const String pt = peakText(), rt = rmsText();
    if (pt != shownPeak || rt != shownRmsText)
    {
        shownPeak = pt; shownRmsText = rt;
        askRepaint (toPx ({ 1990.0f, 470.0f, 190.0f, 170.0f }));
    }
}

// ------------------------------------------------------------------ 30 Hz
void BreathEditor::timerCallback()
{
    const double t = nowS();
    if ((void*) getPeer() != lastPeer || t - lastRendererCheck > 1.0) { useSoftwareRenderer(); trackHostWindow(); }
    sizeKeeper.tick (*this, getWidth(), [this] { return scaleWidth (nhsize::openIndex ("Breath", proc.uiSizeIdx.load(), 3)); }, [this] (int) { setScaleIndex (nhsize::openIndex ("Breath", proc.uiSizeIdx.load(), 3)); });
    if (pendingSince > 0.0 && t - pendingSince > 1.5 && isShowing())                 // chien de garde
    {
        lastPeer = nullptr; useSoftwareRenderer(); repaint(); pendingSince = 0.0;
    }

    // fond : reconstruit quelques images après le dernier redimensionnement, ou si l'échelle de l'écran change
    if (resizeSettle > 0 && --resizeSettle == 0) rebuildBackground();
    if (t - lastScaleCheck > 0.25)
    {
        lastScaleCheck = t;
        const float k = deviceScale();
        if (std::abs (k - bgScale) > 0.01f && resizeSettle == 0) rebuildBackground();
    }

    auto& params = proc.getParameters();
    const Rectangle<int> valuesArea = toPx ({ 380.0f, 1600.0f, 1100.0f, 60.0f }), trimArea = toPx ({ 1980.0f, 1415.0f, 210.0f, 60.0f });

    // changement de preset (flèches, menu, état du projet, MIDI) : le nom tout de suite, ni réglage ni étoile
    const int serial = proc.presetSerial.load();
    if (serial != lastSerial)
    {
        lastSerial = serial;
        for (int i = 0; i < params.size() && i < (int) lastVals.size(); ++i) lastVals[(size_t) i] = params[i]->getValue();
        statusTime = -10.0;
        askRepaint (toPx (zone::presets)); askRepaint (valuesArea); askRepaint (trimArea);
    }

    // réglages (souris, automation, MIDI) -> ligne d'état
    for (int i = 0; i < params.size() && i < (int) lastVals.size(); ++i)
    {
        const float v = params[i]->getValue();
        if (std::abs (v - lastVals[(size_t) i]) > 1.0e-5f)
        {
            lastVals[(size_t) i] = v;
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
            if (id == "midAir" || id == "highAir") askRepaint (valuesArea);
            if (id == "trim") askRepaint (trimArea);
            if (id != "power") proc.presetDirty = true;
        }
    }

    // MIDI Learn
    const int lp = proc.learnParam.load();
    if (lp >= 0) showStatus ("MIDI LEARN  " + proc.getParameters()[lp]->getName (40));
    const int ll = proc.lastLearnedCc.exchange (-1);
    if (ll >= 0)
    {
        const int pi = proc.ccMap[ll].load();
        if (pi >= 0) showStatus ("CC " + String (ll) + "  " + proc.getParameters()[pi]->getName (40));
    }

    // barre de presets : la ligne d'état remplace le nom ~2,5 s après le dernier réglage (pas de fondu croisé)
    const bool st = t - statusTime < 2.5 && status.isNotEmpty();
    const String pillText = st ? status : proc.presetName + (proc.presetDirty.load() ? " *" : "");
    if (st != statusShown || pillText != shownPill) { statusShown = st; shownPill = pillText; askRepaint (toPx (zone::presets)); }

    // boutons
    powerBtn->setState (proc.prm.power->load() > 0.5f);
    linkBtn->setState (proc.prm.link->load() > 0.5f);
    osBtn->setState ((int) proc.prm.quality->load() > 0, isShowing());
    const String osl = osLabel();
    if (osl != osBtn->label) { osBtn->label = osl; osBtn->repaint(); }

    if (proc.glowIdx.load() != lastGlow) { lastGlow = proc.glowIdx.load(); askRepaint (getLocalBounds()); screen.repaint(); }

    tickMeters();
    for (auto* k : { &midKnob, &highKnob, &trimKnob }) k->tick();
    screen.tick();
}
