#pragma once
#include <cmath>
#include <complex>
#include <algorithm>

//==============================================================================
// Breath (Nine Hands DSP) : moteur « air »
//  MID AIR : passe-haut 3 kHz > compresseur, ajouté au signal direct.
//  HIGH AIR : passe-haut 9 kHz > compresseur > compresseur, ajouté au signal direct.
//  Beaucoup d'air sur les passages calmes, peu sur les passages forts.
//==============================================================================
namespace breath
{
    constexpr double kPi = 3.14159265358979323846;

    inline double dbToGain (double d) { return std::pow (10.0, d / 20.0); }
    inline double gainToDb (double g) { return 20.0 * std::log10 (std::max (1.0e-12, g)); }

    //------------------------------------------------------------------ biquad (RBJ), forme transposée directe II
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        void reset() { z1 = z2 = 0; }
        void set (double B0, double B1, double B2, double A0, double A1, double A2)
        {
            b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0;
        }
        void highPass (double f, double q, double fs)
        {
            const double w = 2 * kPi * f / fs, c = std::cos (w), al = std::sin (w) / (2 * q);
            set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
        }
        inline double process (double x)
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };

    //------------------------------------------------------------------ constantes
    inline constexpr double kMidHz = 3000.0, kMidQ = 0.63052, kHighHz = 9000.0, kHighQ = 0.70700;
    inline constexpr double kSlope = 0.75208;                                   // dB retirés par dB au-dessus du seuil
    inline constexpr double kThrMid = 0.0316228, kThrHigh1 = 0.01, kThrHigh2 = 0.1;      // -30, -40, -20 dBFS
    inline constexpr double kFloor = 0.01;                                       // plancher du détecteur, -40 dBFS
    inline constexpr double kRampMs = 64000.0 / 48000.0;                         // suivi des potards

    // Courbes des potards : 33 points, abscisse = racine de la position (0 à 1)
    //  kMidWet, kHighWet : quantité de voie ajoutée ; kHighOut : part placée après le second compresseur de HIGH AIR
    //  kMidDry + kHighDry : gain du signal direct
    inline constexpr double kMidWet[33] = {
        0.00000, 0.01775, 0.04067, 0.06823, 0.09992, 0.13547, 0.17492, 0.21830, 0.26567, 0.31731, 0.37353, 0.43467, 0.50103,
        0.57294, 0.65071, 0.73467, 0.82526, 0.92300, 1.02841, 1.14199, 1.26433, 1.39597, 1.53749, 1.68961, 1.85313, 2.02884,
        2.21757, 2.42023, 2.63772, 2.87095, 3.12104, 3.38923, 3.67679 };
    inline constexpr double kHighWet[33] = {
        0.00000, 0.03253, 0.07588, 0.12937, 0.19237, 0.26482, 0.34733, 0.44055, 0.54522, 0.66251, 0.79374, 0.94023, 1.10352,
        1.28540, 1.48773, 1.71240, 1.96177, 2.23847, 2.54507, 2.88451, 3.26034, 3.67623, 4.13588, 4.64386, 5.20525, 5.82516,
        6.50916, 7.26421, 8.09749, 9.01627, 10.02924, 11.14630, 12.37740 };
    inline constexpr double kHighOut[33] = {
        0.00000, 0.02104, 0.04438, 0.06974, 0.09685, 0.12548, 0.15542, 0.18646, 0.21842, 0.25116, 0.28452, 0.31838, 0.35263,
        0.38716, 0.42190, 0.45676, 0.49168, 0.52660, 0.56148, 0.59628, 0.63095, 0.66548, 0.69982, 0.73396, 0.76787, 0.80153,
        0.83492, 0.86800, 0.90075, 0.93314, 0.96512, 0.99665, 1.02767 };
    inline constexpr double kMidDry[33] = {
        1.00238, 1.00625, 1.01115, 1.01666, 1.02265, 1.02899, 1.03558, 1.04237, 1.04927, 1.05624, 1.06320, 1.07012, 1.07696,
        1.08368, 1.09025, 1.09661, 1.10271, 1.10850, 1.11390, 1.11887, 1.12332, 1.12719, 1.13039, 1.13284, 1.13447, 1.13516,
        1.13481, 1.13329, 1.13052, 1.12634, 1.12060, 1.11315, 1.10384 };
    inline constexpr double kHighDry[33] = {
        0.00000, 0.00436, 0.00980, 0.01611, 0.02309, 0.03052, 0.03827, 0.04630, 0.05458, 0.06309, 0.07178, 0.08063, 0.08960,
        0.09866, 0.10777, 0.11691, 0.12603, 0.13511, 0.14412, 0.15302, 0.16176, 0.17030, 0.17858, 0.18655, 0.19416, 0.20135,
        0.20804, 0.21417, 0.21968, 0.22448, 0.22846, 0.23152, 0.23355 };

    inline double curve (const double (&t)[33], double x)                        // interpolation cubique
    {
        const double p = std::sqrt (std::clamp (x, 0.0, 1.0)) * 32.0; const int i = std::min (31, (int) p); const double f = p - i;
        const double b = t[i], c = t[i + 1], a = i > 0 ? t[i - 1] : 2.0 * b - c, d = i < 31 ? t[i + 2] : 2.0 * c - b;
        return b + 0.5 * f * (c - a + f * (2.0 * a - 5.0 * b + 4.0 * c - d + f * (3.0 * (b - c) + d - a)));
    }

    // coefficient par échantillon d'un lissage dont la demi-vie est donnée en ms (0 = immédiat)
    inline double halfLife (double ms, double fs) { return ms <= 0.0 ? 1.0 : 1.0 - std::exp (-0.69314718055994531 / (ms * 0.001 * fs)); }

    //------------------------------------------------------------------ compresseur d'une voie
    struct Comp
    {
        double thr = 1, floor = 0, envA = 1, envR = 1, gainA = 1, gainR = 1, env = 0, gain = 1;
        void set (double threshold, double flr, double envAtt, double envRel, double gainAtt, double gainRel, double fs)
        {
            thr = threshold; floor = flr;
            envA = halfLife (envAtt, fs); envR = halfLife (envRel, fs); gainA = halfLife (gainAtt, fs); gainR = halfLife (gainRel, fs);
        }
        void reset() { env = floor; gain = 1.0; }
        inline double process (double level)                                      // niveau instantané (valeur absolue)
        {
            const double v = std::max (level, floor);
            env += (v - env) * (v > env ? envA : envR);
            const double t = env > thr ? std::exp (-kSlope * std::log (env / thr)) : 1.0;
            gain += (t - gain) * (t < gain ? gainA : gainR);
            return gain;
        }
    };

    // valeur qui rejoint sa cible en ligne droite
    struct Ramp
    {
        double v = 0, target = 0, step = 0; int left = 0;
        void jump (double x) { v = target = x; left = 0; }
        void to (double x, int len) { if (x == target) return; target = x; left = std::max (1, len); step = (target - v) / left; }
        inline double next() { if (left > 0) { v += step; if (--left == 0) v = target; } return v; }
    };

    //------------------------------------------------------------------ moteur complet (stéréo, au taux suréchantillonné)
    struct Engine
    {
        Biquad hpM[2], hpH[2];
        Comp cm[2], ch1[2], ch2[2];
        Ramp dry, wetM, preH, outH;
        double fs = 96000.0, midAmt = 0, highAmt = 0;
        double link = 1.0;                       // 1 = détecteurs liés gauche / droite
        int rampLen = 64, showCount = 0;
        double lvl = 0, lvlRel = 1;              // niveau des aigus affiché (crête, sans plancher)
        std::complex<double> mAt5k {}, mAt14k {}, hAt14k {};
        double shownMid = 0, shownHigh = 0, shownLevel = 0;

        static std::complex<double> at (const Biquad& b, double f, double fs)
        {
            const double w = 2 * kPi * f / fs; const auto z1 = std::polar (1.0, -w), z2 = z1 * z1;
            return (b.b0 + b.b1 * z1 + b.b2 * z2) / (1.0 + b.a1 * z1 + b.a2 * z2);
        }

        void prepare (double sampleRate)
        {
            fs = sampleRate; rampLen = std::max (1, (int) std::lround (kRampMs * 0.001 * fs));
            for (int c = 0; c < 2; ++c)
            {
                hpM[c].highPass (kMidHz, kMidQ, fs); hpH[c].highPass (kHighHz, kHighQ, fs); hpM[c].reset(); hpH[c].reset();
                //                          enveloppe        gain
                cm[c].set  (kThrMid,   kFloor, 0.0, 50.0,  0.0, 23.0, fs);
                ch1[c].set (kThrHigh1, kFloor, 2.0, 50.0,  1.0, 23.0, fs);
                ch2[c].set (kThrHigh2, 0.0,    2.0, 50.0, 23.0,  3.8, fs);
                cm[c].reset(); ch1[c].reset(); ch2[c].reset();
            }
            mAt5k = at (hpM[0], 5000, fs); mAt14k = at (hpM[0], 14000, fs); hAt14k = at (hpH[0], 14000, fs);
            lvl = 0; lvlRel = halfLife (50.0, fs);
            retarget (true); showCount = 0;
        }

        void setAmounts (double m, double h)
        {
            m = std::clamp (m, 0.0, 1.0); h = std::clamp (h, 0.0, 1.0);
            if (m == midAmt && h == highAmt) return;
            midAmt = m; highAmt = h; retarget (false);
        }

        inline void process (double& l, double& r, int numCh)
        {
            const double d = dry.next(), wm = wetM.next(), ph = preH.next(), oh = outH.next();
            double x[2] = { l, r }, m[2] {}, h[2] {};
            for (int c = 0; c < numCh; ++c) { m[c] = hpM[c].process (x[c]); h[c] = hpH[c].process (x[c]); }

            const bool tied = numCh > 1 && link > 0.5; double gm = 1, g1 = 1, g2 = 1;
            for (int c = 0; c < numCh; ++c)
            {
                if (c == 0 || ! tied)
                {
                    const double am = tied ? std::max (std::abs (m[0]), std::abs (m[1])) : std::abs (m[c]);
                    const double ah = tied ? std::max (std::abs (h[0]), std::abs (h[1])) : std::abs (h[c]);
                    gm = cm[c].process (am);
                    g1 = ch1[c].process (ah);
                    g2 = ch2[c].process (ah * g1 * ph);
                    if (tied) { cm[1] = cm[0]; ch1[1] = ch1[0]; ch2[1] = ch2[0]; }
                }
                x[c] = d * x[c] + wm * gm * m[c] + oh * g2 * ph * g1 * h[c];
            }
            if (++showCount >= 32)
            {
                showCount = 0;
                const double w14 = oh * g2 * ph * g1;
                shownMid  = gainToDb (std::abs (1.0 + wm * gm * mAt5k));
                shownHigh = gainToDb (std::abs (1.0 + w14 * hAt14k / (1.0 + wm * gm * mAt14k)));
            }
            const double pk = std::max (std::abs (m[0]), std::abs (m[1]));
            lvl = pk > lvl ? pk : lvl + (pk - lvl) * lvlRel;
            shownLevel = std::max (shownLevel, lvl);
            l = x[0]; if (numCh > 1) r = x[1];
        }

    private:
        void retarget (bool now)
        {
            const double o = curve (kHighOut, highAmt), w = curve (kHighWet, highAmt);
            const double t[4] = { curve (kMidDry, midAmt) + curve (kHighDry, highAmt), curve (kMidWet, midAmt), o > 1.0e-9 ? w / o : 1.36, o };   // à 0 %, le second compresseur continue de suivre le signal
            Ramp* q[4] = { &dry, &wetM, &preH, &outH };
            for (int i = 0; i < 4; ++i) { if (now) q[i]->jump (t[i]); else q[i]->to (t[i], rampLen); }
        }
    };
}
