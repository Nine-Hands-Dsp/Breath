// Vérifications du moteur + captures de l'interface de Breath (hors plugin) : tools/render
#include "PluginEditor.h"
#include <random>
using namespace juce;

//------------------------------------------------------------------ matière de test : batterie, basse, nappe, charlestons (stéréo)
struct TestMusic
{
    double fs; std::mt19937 rng { 11 }; std::normal_distribution<double> nd { 0.0, 1.0 };
    double t = 0, bassPh = 0, padPh[3] {}, snLp = 0, hatHp = 0, hatX = 0, bLp = 0;
    explicit TestMusic (double f) : fs (f) {}
    void next (float& L, float& R)
    {
        const double bpm = 124.0, beat = t * bpm / 60.0, b = std::fmod (beat, 1.0);
        const int bar16 = (int) std::floor (beat * 4.0) % 16;
        // grosse caisse
        const double kick = std::exp (-b * 9.0) * std::sin (2 * MathConstants<double>::pi * (48.0 * b + 140.0 * (1 - std::exp (-b * 30.0)) / 30.0)) * 0.9;
        // caisse claire (temps 2 et 4)
        const int beatN = (int) std::floor (beat) % 4;
        double sn = 0;
        if (beatN == 1 || beatN == 3) { snLp += 0.35 * (nd (rng) - snLp); sn = (snLp * 0.9 + std::sin (2 * MathConstants<double>::pi * 190 * b) * 0.4) * std::exp (-b * 14.0) * 0.8; }
        // charlestons (doubles croches)
        const double h16 = std::fmod (beat * 4.0, 1.0);
        const double w = nd (rng); const double hp = w - hatX; hatX = w; hatHp = 0.6 * hatHp + 0.4 * hp;
        const double hat = hatHp * std::exp (-h16 * 30.0) * (bar16 % 2 ? 0.18 : 0.28);
        // basse
        static const double notes[4] = { 41.2, 41.2, 49.0, 36.7 };
        bassPh += notes[(int) std::floor (beat / 4.0) % 4] / fs; bassPh -= std::floor (bassPh);
        const double saw = 2.0 * bassPh - 1.0; bLp += 0.08 * (saw - bLp);
        const double bass = bLp * 0.55 * (0.7 + 0.3 * std::exp (-h16 * 4.0));
        // nappe
        double pad = 0; static const double pf[3] = { 220.0, 277.2, 329.6 };
        for (int k = 0; k < 3; ++k) { padPh[k] += pf[k] / fs; pad += std::sin (2 * MathConstants<double>::pi * padPh[k]) * 0.06; }
        const double m = kick + sn + bass + pad;
        L = (float) (m + hat * 1.0 + pad * 0.3); R = (float) (m + hat * 0.6 - pad * 0.3);
        t += 1.0 / fs;
    }
};


static void setP (BreathProcessor& p, const char* id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); }

// gain (dB) apporté à un sinus stable : RMS sortie / RMS entrée, sur la dernière seconde
static double sineGain (double f, double levelDb, float mid, float high, int q = 1, double fs = 48000.0)
{
    const int B = 512;
    BreathProcessor p; p.setPlayConfigDetails (2, 2, fs, B);
    setP (p, "midAir", mid); setP (p, "highAir", high); setP (p, "quality", (float) q);
    p.prepareToPlay (fs, B);
    MidiBuffer midi; AudioBuffer<float> buf (2, B);
    const double a = Decibels::decibelsToGain (levelDb); double ph = 0, ei = 0, eo = 0;
    const int blocks = (int) (2.0 * fs / B);
    for (int k = 0; k < blocks; ++k)
    {
        for (int i = 0; i < B; ++i) { const float v = (float) (a * std::sin (ph)); ph += 2 * MathConstants<double>::pi * f / fs; buf.setSample (0, i, v); buf.setSample (1, i, v); if (k > blocks / 2) ei += (double) v * v; }
        p.processBlock (buf, midi);
        if (k > blocks / 2) for (int i = 0; i < B; ++i) eo += (double) buf.getSample (0, i) * buf.getSample (0, i);
    }
    return 10 * std::log10 (eo / ei);
}

// distorsion : part hors fondamentale (dB) d'un sinus
static double thd (double f, double levelDb, float mid, float high, int q, double fs = 48000.0)
{
    const int B = 512, order = 15, N = 1 << order;
    BreathProcessor p; p.setPlayConfigDetails (2, 2, fs, B);
    setP (p, "midAir", mid); setP (p, "highAir", high); setP (p, "quality", (float) q);
    p.prepareToPlay (fs, B);
    MidiBuffer midi; AudioBuffer<float> buf (2, B); std::vector<float> y;
    const double a = Decibels::decibelsToGain (levelDb); double ph = 0;
    for (int k = 0; k < (int) (1.5 * fs / B); ++k)
    {
        for (int i = 0; i < B; ++i) { const float v = (float) (a * std::sin (ph)); ph += 2 * MathConstants<double>::pi * f / fs; buf.setSample (0, i, v); buf.setSample (1, i, v); }
        p.processBlock (buf, midi);
        for (int i = 0; i < B; ++i) y.push_back (buf.getSample (0, i));
    }
    dsp::FFT fft (order); std::vector<float> w ((size_t) N * 2, 0.0f);
    const size_t off = y.size() - (size_t) N;
    for (int n = 0; n < N; ++n) w[(size_t) n] = (float) (y[off + (size_t) n] * (0.5 - 0.5 * std::cos (2 * MathConstants<double>::pi * n / N)));
    fft.performFrequencyOnlyForwardTransform (w.data());
    const double bin = fs / N; const int k0 = (int) std::round (f / bin);
    double sig = 0, rest = 0;
    for (int k = (int) (20 / bin); k < N / 2; ++k) { const double pw = (double) w[(size_t) k] * w[(size_t) k]; if (std::abs (k - k0) <= 4) sig += pw; else rest += pw; }
    return 10 * std::log10 (rest / sig + 1e-30);
}

static void snap (Component& c, const String& name, float scale)
{
    auto img = c.createComponentSnapshot (c.getLocalBounds(), true, scale);
    File out = File::getCurrentWorkingDirectory().getChildFile (name);
    out.deleteFile();
    FileOutputStream os (out); PNGImageFormat png; png.writeImageToStream (img, os);
    std::cout << "ecrit " << out.getFullPathName() << " (" << img.getWidth() << "x" << img.getHeight() << ")\n";
}

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI init;
    const bool shotsOnly = argc > 1 && String (argv[1]) == "shots";
    const double fs = 48000.0; const int B = 512;
    MidiBuffer midi;
    if (argc > 1 && String (argv[1]) == "ecran")
    {
        BreathProcessor p; p.setPlayConfigDetails (2, 2, fs, B); p.loadFactoryPreset (2); p.prepareToPlay (fs, B);
        BreathEditor ed (p); ed.setSize (1175, 900); ed.renderScale = 1.0f; ed.rebuildBackground();
        File ("/tmp/ecran").createDirectory();
        TestMusic tm (fs); AudioBuffer<float> buf (2, B);
        const int perFrame = (int) std::round (fs / 30.0 / B * 1.0);    // ~ 3 blocs par image (30 i/s)
        for (int fr = 0; fr < 180; ++fr)
        {
            for (int k = 0; k < jmax (1, perFrame); ++k)
            {
                for (int i = 0; i < B; ++i) { float a, b; tm.next (a, b); buf.setSample (0, i, a * 0.5f); buf.setSample (1, i, b * 0.5f); }
                p.processBlock (buf, midi);
            }
            ed.timerCallback();
            if (fr < 30) continue;
            auto img = ed.createComponentSnapshot (ed.screen.getBounds().expanded (4), true, 1.0f);
            File out = File ("/tmp/ecran").getChildFile (String (fr).paddedLeft ('0', 4) + ".png");
            out.deleteFile(); FileOutputStream os (out); PNGImageFormat png; png.writeImageToStream (img, os);
        }
        return 0;
    }
    if (argc > 1 && String (argv[1]) == "gif")
    {
        BreathProcessor p; p.setPlayConfigDetails (2, 2, fs, B); p.prepareToPlay (fs, B);
        BreathEditor ed (p); ed.setSize (1175, 900); ed.renderScale = 2.0f;
        ed.rebuildBackground();
        auto* q = p.apvts.getParameter ("highAir");
        int f = 0;
        auto frame = [&] (float v)
        {
            q->setValueNotifyingHost (v);
            ed.timerCallback();
            auto img = ed.createComponentSnapshot (ed.highKnob.getBounds().expanded (6), true, 2.0f);
            File out = File ("/tmp/gif").getChildFile (String (f++).paddedLeft ('0', 4) + ".png");
            out.deleteFile(); FileOutputStream os (out); PNGImageFormat png; png.writeImageToStream (img, os);
        };
        File ("/tmp/gif").createDirectory();
        for (int i = 0; i < 10; ++i) frame (0.0f);
        for (int i = 0; i <= 60; ++i) frame ((float) i / 60.0f);            // lent (2 s)
        for (int i = 0; i < 8; ++i) frame (1.0f);
        for (int i = 0; i <= 12; ++i) frame (1.0f - (float) i / 12.0f);      // rapide (0,4 s)
        for (int i = 0; i < 8; ++i) frame (0.0f);
        for (int i = 0; i <= 5; ++i) frame ((float) i / 5.0f);               // très rapide
        for (int i = 0; i < 12; ++i) frame (1.0f);
        return 0;
    }

    if (! shotsOnly)
    {
        //---------------------------------------------------------- 1. comportement dynamique : gain selon le niveau
        std::cout << "== Gain apporte selon le niveau (dB), reglage a 100 % ==\n";
        std::cout << "  niveau dBFS        -70    -60    -50    -40    -30    -20    -10     -3\n";
        for (auto [f, m, h, name] : { std::tuple<double, float, float, const char*> { 5000.0, 100.0f, 0.0f, "MID  5 kHz " },
                                      { 3500.0, 100.0f, 0.0f, "MID  3.5 kHz" }, { 12000.0, 0.0f, 100.0f, "HIGH 12 kHz" },
                                      { 9000.0, 0.0f, 100.0f, "HIGH 9 kHz " }, { 1000.0, 100.0f, 100.0f, "BOTH 1 kHz " } })
        {
            std::cout << "  " << name << "   ";
            for (double lv : { -70.0, -60.0, -50.0, -40.0, -30.0, -20.0, -10.0, -3.0 }) std::cout << String (sineGain (f, lv, m, h), 2).paddedLeft (' ', 7);
            std::cout << "\n";
        }
        std::cout << "== Reglage a 50 % (MID 5 kHz / HIGH 12 kHz) ==\n   ";
        for (double lv : { -60.0, -40.0, -20.0, -6.0 }) std::cout << "  " << lv << " dB : " << String (sineGain (5000.0, lv, 50.0f, 0.0f), 2) << " / " << String (sineGain (12000.0, lv, 0.0f, 50.0f), 2);
        std::cout << "\n";

        //---------------------------------------------------------- 2. réponse en fréquence (niveau faible / fort)
        for (double lv : { -50.0, -12.0 })
        {
            std::cout << "== Reponse a " << lv << " dBFS, MID 50 / HIGH 50 ==\n  ";
            for (double f : { 100.0, 500.0, 1000.0, 2000.0, 3000.0, 5000.0, 7000.0, 10000.0, 14000.0, 18000.0 })
                std::cout << (f >= 1000 ? String (f / 1000.0, 1) + "k" : String ((int) f)) << " " << String (sineGain (f, lv, 50.0f, 50.0f), 2) << "   ";
            std::cout << "\n";
        }
        std::cout << "== Neutre a 0 % (doit etre 0 dB) : 1 kHz " << String (sineGain (1000.0, -20.0, 0, 0), 3) << "  10 kHz " << String (sineGain (10000.0, -20.0, 0, 0), 3) << "\n";

        //---------------------------------------------------------- 3. harmoniques (part « exciter ») et repliement selon le suréchantillonnage
        std::cout << "== Harmoniques + repliement (dB sous la fondamentale), HIGH 100 % ==\n";
        for (double f : { 3000.0, 7000.0, 11000.0 })
        {
            std::cout << "  " << f << " Hz -6 dBFS :";
            for (int q = 0; q < 3; ++q) std::cout << "  " << BreathProcessor::osFactor (q) << "x " << String (thd (f, -6.0, 100.0f, 100.0f, q), 1);
            std::cout << "\n";
        }

        //---------------------------------------------------------- 3 bis. sur de la musique : gain réel par bande
        std::cout << "== Musique (crete ~ -6 dBFS) : gain 3-9 kHz / > 9 kHz / global ==\n";
        for (auto [m, h] : { std::pair<float, float> { 50, 0 }, { 100, 0 }, { 0, 50 }, { 0, 100 }, { 50, 50 }, { 100, 100 } })
        {
            BreathProcessor p; p.setPlayConfigDetails (2, 2, fs, B); setP (p, "midAir", m); setP (p, "highAir", h);
            p.prepareToPlay (fs, B);
            TestMusic tm (fs); AudioBuffer<float> buf (2, B);
            breath::Split3 si, so; si.prepare (fs); so.prepare (fs);
            double eiM = 0, eoM = 0, eiH = 0, eoH = 0, eiA = 0, eoA = 0;
            const int blocks = (int) (8 * fs / B);
            for (int k = 0; k < blocks; ++k)
            {
                float in[B];
                for (int i = 0; i < B; ++i) { float a, b; tm.next (a, b); a *= 0.5f; b *= 0.5f; buf.setSample (0, i, a); buf.setSample (1, i, b); in[i] = a; }
                p.processBlock (buf, midi);
                for (int i = 0; i < B; ++i)
                {
                    double l1, m1, h1, l2, m2, h2; const double y = buf.getSample (0, i);
                    si.process (0, in[i], l1, m1, h1); so.process (0, y, l2, m2, h2);
                    if (k > 40) { eiM += m1 * m1; eoM += m2 * m2; eiH += h1 * h1; eoH += h2 * h2; eiA += (double) in[i] * in[i]; eoA += y * y; }
                }
            }
            std::cout << "  MID " << m << " HIGH " << h << " :  " << String (10 * std::log10 (eoM / eiM), 2) << " / " << String (10 * std::log10 (eoH / eiH), 2)
                      << " / " << String (10 * std::log10 (eoA / eiA), 2) << " dB\n";
        }

        //---------------------------------------------------------- 4. LINK
        {
            BreathProcessor p; p.setPlayConfigDetails (2, 2, fs, B); p.prepareToPlay (fs, B);
            setP (p, "midAir", 20.0f); setP (p, "highAir", 40.0f); p.timerCallback();
            setP (p, "link", 1.0f); p.timerCallback();
            setP (p, "midAir", 35.0f); p.timerCallback();
            std::cout << "== LINK : mid 20->35, high 40 -> " << p.prm.highAir->load() << " (attendu 55)\n";
        }

        //---------------------------------------------------------- 5. latence et CPU
        for (int q = 0; q < 3; ++q)
        {
            BreathProcessor p; p.setPlayConfigDetails (2, 2, fs, B); setP (p, "quality", (float) q); setP (p, "midAir", 60); setP (p, "highAir", 60);
            p.prepareToPlay (fs, B);
            TestMusic tm (fs); AudioBuffer<float> buf (2, B); double cpu = 0;
            const int blocks = (int) (10 * fs / B);
            for (int k = 0; k < blocks; ++k)
            {
                for (int i = 0; i < B; ++i) { float a, b; tm.next (a, b); buf.setSample (0, i, a); buf.setSample (1, i, b); }
                const double t0 = Time::getMillisecondCounterHiRes();
                p.processBlock (buf, midi);
                cpu += Time::getMillisecondCounterHiRes() - t0;
            }
            std::cout << "== " << BreathProcessor::osFactor (q) << "x : latence " << p.getLatencySamples() << " ech., CPU " << String (cpu / 100.0, 2) << " %\n";
        }
    }

    //-------------------------------------------------------------- 6. captures (100 % = 1175 x 900, x2 = repère du design 2350 x 1800)
    auto runWith = [&] (BreathProcessor& p, BreathEditor& ed, double secs)
    {
        TestMusic tm (fs); AudioBuffer<float> buf (2, B);
        const int blocks = (int) (secs * fs / B);
        for (int k = 0; k < blocks; ++k)
        {
            for (int i = 0; i < B; ++i) { float a, b; tm.next (a, b); buf.setSample (0, i, a * 0.5f); buf.setSample (1, i, b * 0.5f); }
            p.processBlock (buf, midi);
            if (k % 3 == 0) ed.timerCallback();
        }
        for (int i = 0; i < 4; ++i) ed.timerCallback();
    };
    auto settle = [] (BreathEditor& ed) { ed.renderScale = 2.0f; for (int i = 0; i < 6; ++i) ed.timerCallback(); ed.rebuildBackground(); for (int i = 0; i < 3; ++i) ed.timerCallback(); };
    {
        BreathProcessor p; p.setPlayConfigDetails (2, 2, fs, B);
        p.loadFactoryPreset (2);                                       // Lead Vocal Air
        p.prepareToPlay (fs, B);
        BreathEditor ed (p); ed.setSize (1175, 900); settle (ed);
        runWith (p, ed, 6.0);
        ed.statusTime = -10; ed.timerCallback();
        snap (ed, "breath_overview.png", 2.0f);
        ed.showStatus ("HIGH AIR  60 %"); ed.timerCallback();
        snap (ed, "breath_status.png", 2.0f);
    }
    {
        // état du mockup : MID / HIGH 50 %, TRIM 0 dB, sans son (comparaison avec le rendu de référence)
        BreathProcessor p; p.setPlayConfigDetails (2, 2, fs, B); p.prepareToPlay (fs, B);
        setP (p, "midAir", 50.0f); setP (p, "highAir", 50.0f);
        BreathEditor ed (p); ed.setSize (1175, 900); settle (ed);
        ed.statusTime = -10; ed.timerCallback();
        snap (ed, "breath_mockup_state.png", 2.0f);
    }
    {
        BreathProcessor p; p.setPlayConfigDetails (2, 2, fs, B);
        p.loadFactoryPreset (10);                                      // Mix Bus Air (LINK)
        p.prepareToPlay (fs, B);
        BreathEditor ed (p); ed.setSize (1175, 900); settle (ed);
        runWith (p, ed, 6.0);
        ed.statusTime = -10; ed.timerCallback();
        snap (ed, "breath_link.png", 2.0f);
        ed.setSize (BreathUi::kW, BreathUi::kH); ed.renderScale = 1.0f; settle (ed); ed.renderScale = 1.0f; ed.rebuildBackground();
        ed.timerCallback();
        snap (ed, "breath_60.png", 1.0f);
        for (int q = 0; q < 3; ++q)                                    // bouton OFF / 2X / 4X
        {
            setP (p, "quality", (float) q);
            for (int i = 0; i < 40; ++i) ed.timerCallback();
            snap (ed, "breath_60_os" + String (q) + ".png", 1.0f);
        }
    }
    return 0;
}
