#pragma once
#include <cmath>
#include <complex>
#include <algorithm>

//==============================================================================
// Breath (Nine Hands DSP) : moteur « air »
//  MID AIR : plateau aigu de présence (montée à partir de ~2 kHz, léger creux vers 1,3 kHz, grave relevé de ~0,6 dB à 100 %) ;
//  HIGH AIR : air au-dessus de ~9 kHz, en série. Les deux suivent des tables de réglages calées sur des mesures
//  (tiers d'octave, 24 déc. 2026), interpolées entre les positions mesurées. Égalisation linéaire : ni distorsion, ni
//  compression, ni latence propre ; même traitement sur les deux canaux.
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
        void lowPass (double f, double q, double fs)
        {
            const double w = 2 * kPi * f / fs, c = std::cos (w), al = std::sin (w) / (2 * q);
            set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
        }
        void peak (double f, double q, double db, double fs)
        {
            const double A = std::pow (10.0, db / 40.0), w = 2 * kPi * f / fs, c = std::cos (w), al = std::sin (w) / (2 * q);
            set (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
        }
        void highShelf (double f, double slope, double db, double fs)
        {
            const double A = std::pow (10.0, db / 40.0), w = 2 * kPi * f / fs, c = std::cos (w), s = std::sin (w);
            const double al = s / 2 * std::sqrt ((A + 1 / A) * (1 / slope - 1) + 2), sa = 2 * std::sqrt (A) * al;
            set (A * ((A + 1) + (A - 1) * c + sa), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sa),
                 (A + 1) - (A - 1) * c + sa, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sa);
        }
        inline double process (double x)
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };

    //------------------------------------------------------------------ tables de réglages
    // Tables mesurées (calage 24 déc. 2026) : réponse en fréquence par position de potard.
    // MID : gain (dB), cloche (f, Q, dB), plateau aigu (f, Q, dB), plateau aigu (f, Q, dB) ; 21 positions de 0 à 100 % (pas de 5 %).
    inline constexpr double kMidTab[21][10] = {
        { 0, 1391.4, 0.871, 0, 1980.6, 1.174, 0, 3090.4, 0.594, 0 },
        { 0.040206, 2727.51, 0.718697, -0.763828, 2532.46, 1.00654, 0.270867, 2400, 0.6686, 0.861744 },
        { 0.0668795, 2677.02, 0.707651, -1.1553, 2541.83, 0.991101, 0.53288, 2400, 0.670085, 1.27197 },
        { 0.0918841, 2583.79, 0.69548, -1.44583, 2506.44, 1.00553, 0.698457, 2442.22, 0.661544, 1.68844 },
        { 0.116401, 2477.73, 0.665731, -1.53949, 2460.79, 1.04854, 0.813765, 2690.03, 0.650085, 2.10672 },
        { 0.141283, 2387.8, 0.655887, -1.67642, 2416.78, 1.11442, 0.907724, 2780.93, 0.647062, 2.51511 },
        { 0.166598, 2292.13, 0.65676, -1.83837, 2374.94, 1.17481, 0.9871, 2796.79, 0.641113, 2.91699 },
        { 0.192462, 2185.04, 0.663848, -1.99693, 2338.36, 1.2265, 1.06236, 2801.26, 0.631041, 3.30758 },
        { 0.218999, 2075.52, 0.674684, -2.13822, 2307.32, 1.27122, 1.13699, 2813.82, 0.620912, 3.68717 },
        { 0.246354, 1973.01, 0.687719, -2.263, 2280.45, 1.31026, 1.21704, 2831.07, 0.613302, 4.05235 },
        { 0.27466, 1880.51, 0.702129, -2.3763, 2256.16, 1.34271, 1.31082, 2847.83, 0.608128, 4.39683 },
        { 0.304045, 1798.08, 0.717325, -2.48129, 2233.06, 1.36661, 1.42733, 2862.77, 0.60462, 4.71318 },
        { 0.33464, 1724.57, 0.732895, -2.57816, 2210.21, 1.38011, 1.5758, 2877.97, 0.602104, 4.99348 },
        { 0.36658, 1658.33, 0.748709, -2.6648, 2187.14, 1.38202, 1.76636, 2897.73, 0.600145, 5.2287 },
        { 0.4, 1597.9, 0.764884, -2.73841, 2163.69, 1.37177, 2.01202, 2927.45, 0.598519, 5.40674 },
        { 0.435045, 1542.63, 0.781638, -2.79753, 2139.64, 1.34928, 2.3307, 2973.09, 0.597139, 5.51049 },
        { 0.471895, 1492.88, 0.799156, -2.84504, 2114.62, 1.31561, 2.74292, 3040.06, 0.596, 5.52018 },
        { 0.510759, 1449.55, 0.817613, -2.89287, 2088.19, 1.27462, 3.25514, 3128.13, 0.595106, 5.43009 },
        { 0.551831, 1412.12, 0.837457, -2.96426, 2060.28, 1.23444, 3.81984, 3217.7, 0.594118, 5.28877 },
        { 0.595234, 1377.28, 0.858954, -3.09478, 2031.03, 1.20602, 4.28607, 3242.26, 0.591016, 5.24945 },
        { 0.641557, 1351.06, 0.881082, -3.19011, 2000.2, 1.16102, 5.06359, 3399.67, 0.592329, 4.89778 }
    };
    // HIGH (en série) : gain (dB), cloche (f, Q, dB), plateau aigu (f, Q, dB), cloche (f, Q, dB) ; positions kHighX.
    inline constexpr double kHighX[11] = { 0, 0.03, 0.06, 0.12, 0.25, 0.38, 0.5, 0.62, 0.75, 0.88, 1.0 };
    inline constexpr double kHighTab[11][10] = {
        { 0, 1500, 0.8, 0, 9000, 0.7, 0, 4000, 1, 0 },
        { 2.1825e-05, 2393.27, 1.56102, -0.182947, 9738.93, 0.685903, 0.014463, 5445.4, 0.784021, -0.230573 },
        { -0.00114649, 2270.7, 2.22168, -0.283786, 12174.8, 0.915971, 0.0626442, 5027.88, 0.781751, -0.369666 },
        { -0.00197634, 2221.83, 2.57168, -0.434409, 11740.4, 1.02352, 0.181495, 4748.08, 0.821018, -0.566086 },
        { -0.00179012, 2189.17, 2.41184, -0.61825, 10913.1, 0.86658, 0.543385, 4604.45, 0.84863, -0.833273 },
        { 0.00014379, 2144.79, 2.16181, -0.728963, 10278, 0.78911, 1.02719, 4517.55, 0.850503, -1.01345 },
        { 0.00440787, 2065.77, 1.97142, -0.791866, 9726.11, 0.748952, 1.60716, 4386.63, 0.829993, -1.12596 },
        { 0.0116703, 1899.85, 2.12841, -0.806752, 9060.03, 0.724431, 2.04558, 4057.09, 0.775604, -1.20236 },
        { 0.0198757, 1762.44, 2.38442, -0.868558, 8989.05, 0.708202, 2.35426, 3575.02, 0.768577, -1.17066 },
        { 0.0358852, 1652.47, 1.94265, -0.932022, 8979.47, 0.71212, 2.64888, 3185.01, 0.786851, -1.00357 },
        { 0.0582957, 1510.83, 1.80787, -1.087, 8927.49, 0.715576, 2.94614, 2681.23, 0.880529, -0.830922 }
    };

    // plateau aigu RBJ défini par son Q (forme de la mesure : léger creux avant la montée)
    inline void highShelfQ (Biquad& b, double f, double q, double db, double fs)
    {
        const double A = std::pow (10.0, db / 40.0), w = 2 * kPi * std::min (f, 0.45 * fs) / fs, c = std::cos (w), s = std::sin (w);
        const double al = s / (2 * q), sa = 2 * std::sqrt (A) * al;
        b.set (A * ((A + 1) + (A - 1) * c + sa), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sa),
               (A + 1) - (A - 1) * c + sa, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sa);
    }

    // gain (dB) d'un biquad à la fréquence f
    inline double biquadDbAt (const Biquad& b, double f, double fs)
    {
        const double w = 2 * kPi * f / fs;
        const std::complex<double> z1 = std::polar (1.0, -w), z2 = z1 * z1;
        const auto h = (b.b0 + b.b1 * z1 + b.b2 * z2) / (1.0 + b.a1 * z1 + b.a2 * z2);
        return gainToDb (std::abs (h));
    }

    // paramètres interpolés d'une table (position 0..1)
    inline void lerpRow (const double (*tab)[10], const double* xs, int n, double x, double* out)
    {
        x = std::clamp (x, 0.0, 1.0);
        int i = 0;
        while (i < n - 2 && x > xs[i + 1]) ++i;
        const double t = (x - xs[i]) / (xs[i + 1] - xs[i]);
        for (int k = 0; k < 10; ++k) out[k] = tab[i][k] + (tab[i + 1][k] - tab[i][k]) * t;
    }

    //------------------------------------------------------------------ moteur complet (stéréo, au taux suréchantillonné)
    // MID AIR et HIGH AIR : égalisation calée sur la mesure (aucune distorsion, aucune compression, aucune latence propre).
    struct Engine
    {
        Biquad eq[2][6];                         // MID : cloche, plateau, plateau ; HIGH : cloche, plateau, cloche
        double gain = 1.0, gainT = 1.0;
        double fs = 96000.0;
        double midAmt = 0, highAmt = 0, midSm = 0, highSm = 0, aAmt = 0;
        double lastMid = -1, lastHigh = -1;
        double link = 1.0;                       // gardé pour l'interface (l'égalisation est la même sur les deux canaux)
        int coefCount = 0;
        double hpZ[2] {}, hpA = 0, envA = 0, envR = 0, env[2] {};
        double shownMid = 0, shownHigh = 0;      // gain apporté (dB) : à 5 kHz pour MID, ajout de HIGH à 14 kHz
        double shownLevel = 0;                   // niveau des aigus (> 3 kHz), pour l'écran

        void prepare (double sampleRate)
        {
            fs = sampleRate;
            aAmt = 1.0 - std::exp (-1.0 / (0.02 * fs));
            hpA  = std::exp (-2 * kPi * 3000.0 / fs);
            envA = 1.0 - std::exp (-1.0 / (0.002 * fs));
            envR = 1.0 - std::exp (-1.0 / (0.12 * fs));
            midSm = midAmt; highSm = highAmt; lastMid = lastHigh = -1;
            updateCoefs();
            gain = gainT;
            for (auto& ch : eq) for (auto& b : ch) b.reset();
            hpZ[0] = hpZ[1] = env[0] = env[1] = 0;
            coefCount = 0;
        }

        void setAmounts (double m, double h) { midAmt = std::clamp (m, 0.0, 1.0); highAmt = std::clamp (h, 0.0, 1.0); }

        void updateCoefs()
        {
            if (std::abs (midSm - lastMid) < 1.0e-6 && std::abs (highSm - lastHigh) < 1.0e-6) return;
            lastMid = midSm; lastHigh = highSm;
            static const double midX[21] = { 0, .05, .1, .15, .2, .25, .3, .35, .4, .45, .5, .55, .6, .65, .7, .75, .8, .85, .9, .95, 1 };
            double m[10], h[10];
            lerpRow (kMidTab, midX, 21, midSm, m);
            lerpRow (kHighTab, kHighX, 11, highSm, h);
            for (int c = 0; c < 2; ++c)
            {
                eq[c][0].peak (std::min (m[1], 0.45 * fs), m[2], m[3], fs);
                highShelfQ (eq[c][1], m[4], m[5], m[6], fs);
                highShelfQ (eq[c][2], m[7], m[8], m[9], fs);
                eq[c][3].peak (std::min (h[1], 0.45 * fs), h[2], h[3], fs);
                highShelfQ (eq[c][4], h[4], h[5], h[6], fs);
                eq[c][5].peak (std::min (h[7], 0.45 * fs), h[8], h[9], fs);
            }
            gainT = dbToGain (m[0] + h[0]);
            shownMid  = m[0] + biquadDbAt (eq[0][0], 5000, fs) + biquadDbAt (eq[0][1], 5000, fs) + biquadDbAt (eq[0][2], 5000, fs);
            shownHigh = h[0] + biquadDbAt (eq[0][3], 14000, fs) + biquadDbAt (eq[0][4], 14000, fs) + biquadDbAt (eq[0][5], 14000, fs);
        }

        inline void process (double& l, double& r, int numCh)
        {
            midSm += (midAmt - midSm) * aAmt; highSm += (highAmt - highSm) * aAmt;
            if (++coefCount >= 32) { coefCount = 0; updateCoefs(); }
            gain += (gainT - gain) * aAmt;

            double x[2] = { l, r };
            for (int c = 0; c < numCh; ++c)
            {
                // niveau des aigus pour l'écran (passe-haut 1er ordre à 3 kHz + suivi crête)
                const double hp = x[c] - hpZ[c]; hpZ[c] = x[c] * (1 - hpA) + hpZ[c] * hpA;
                const double a = std::abs (hp);
                env[c] += (a - env[c]) * (a > env[c] ? envA : envR);

                double y = x[c];
                for (auto& b : eq[c]) y = b.process (y);
                x[c] = y * gain;
            }
            shownLevel = std::max (shownLevel, std::max (env[0], numCh > 1 ? env[1] : 0.0));
            l = x[0]; if (numCh > 1) r = x[1];
        }
    };
}
