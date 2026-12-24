#pragma once
#include <cmath>
#include <complex>
#include <algorithm>

//==============================================================================
// Breath (Nine Hands DSP) : moteur « air »
//  MID AIR et HIGH AIR : voies latérales d'aigus ajoutées au signal direct, dont le gain baisse quand leur niveau monte
//  (beaucoup d'air sur les passages calmes, peu sur les passages forts), attaque ~0,3 ms, relâchement ~80 ms.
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

    //------------------------------------------------------------------ modèle
    // Sortie = G · ( x + fM·cM·SM(x) + fH·cH·SH(x) ).  SM / SH : voies latérales fixes (deux branches chacune).
    // c = k · (1 + (e / T)^n)^(-r/n) : gain de la voie selon son niveau e (détecteur crête de la voie latérale, rapporté
    // au niveau RMS d'un bruit blanc), avec G, k, T, n, r interpolés selon la position du potard.
    inline constexpr double kSM[9] = { 330.414, 0.3, 13142, 0.465263, 1243.77, 0.400665, 1455.37, 0.444274, 0.194491 };   // f1, q1, f2, q2, f3, q3, f4, q4, part de la branche basse
    inline constexpr double kSH[9] = { 532.442, 0.3, 7048.16, 1.33526, 1089.8, 0.84413, 8242.4, 0.671838, 0.0504413 };
    inline constexpr double kCalM = 2.1010318, kCalH = 1.5298180;   // lecture du détecteur pour un bruit blanc RMS 1
    inline constexpr double kAttack = 0.00032427244, kRelease = 0.080994382;   // détecteur MID (secondes)
    // HIGH : détecteur crête rapide, puis gain lissé en échelle logarithmique (attaque quand le gain baisse, retour quand il remonte)
    inline constexpr double kAttackH = 0.00038356470, kReleaseH = 0.022538313;
    inline constexpr double kGainAttH = 0.0075250889, kGainRelH = 0.055437428;
    inline constexpr double kPosX[5] = { 0, 0.25, 0.5, 0.75, 1 };
    inline constexpr double kMidLaw[5][5]  = { { 0, 0, -39.6351, 14.2653, 0.753563 }, { 0.853116, 0.76632, -39.6351, 14.2653, 0.753563 }, { 1.07586, 1.45976, -39.6341, 10.6789, 0.753271 }, { 1.08587, 2.32277, -39.62, 14.0284, 0.753464 }, { 0.877436, 3.39803, -39.6199, 14.0648, 0.7534 } };    // G (dB), k, T (dBFS), n, r
    inline constexpr double kHighLaw[5][5] = { { 0, 0, -43.0727, 4.32102, 0.735736 }, { 1.05156, 1.76833, -43.0727, 4.32102, 0.735736 }, { 1.47202, 4.06375, -41.7807, 2.12108, 0.852301 }, { 1.73725, 6.55124, -41.5461, 3.35482, 0.937557 }, { 1.84683, 10.1092, -43.7744, 7.36508, 0.933168 } };
    // MID et HIGH ensemble : facteurs sur chaque voie et correction du gain fixe, grille 3 x 3 (positions 0 / 0,5 / 1)
    inline constexpr double kFM[3][3] = { { 1, 1, 1 }, { 1, 0.876, 0.842 }, { 1, 0.86, 0.822 } };
    inline constexpr double kFH[3][3] = { { 1, 1, 1 }, { 1, 0.892, 0.903 }, { 1, 0.909, 0.916 } };
    inline constexpr double kDG[3][3] = { { 0, 0, 0 }, { 0, -0.156, -0.204 }, { 0, -0.135, -0.181 } };

    inline void lerp5 (const double (*t)[5], double x, double* o)
    {
        x = std::clamp (x, 0.0, 1.0); const int i = std::min (3, (int) (x * 4.0)); const double u = x * 4.0 - i;
        for (int k = 0; k < 5; ++k) o[k] = t[i][k] + (t[i + 1][k] - t[i][k]) * u;
    }
    inline double bilin3 (const double (*t)[3], double m, double h)
    {
        m = std::clamp (m, 0.0, 1.0) * 2.0; h = std::clamp (h, 0.0, 1.0) * 2.0;
        const int i = std::min (1, (int) m), j = std::min (1, (int) h); const double u = m - i, v = h - j;
        return (t[i][j] * (1 - u) + t[i + 1][j] * u) * (1 - v) + (t[i][j + 1] * (1 - u) + t[i + 1][j + 1] * u) * v;
    }

    // voie latérale : (part · HP2 · HP2 · LP) + (HP · HP), avec son détecteur
    struct Side
    {
        Biquad a1, a2, a3, b1, b2;
        double part = 0, env = 0;
        void design (const double* p, double fs)
        {
            a1.highPass (p[0], p[1], fs); a2.highPass (p[0], p[1], fs); a3.lowPass (std::min (p[2], 0.45 * fs), p[3], fs);
            b1.highPass (p[4], p[5], fs); b2.highPass (p[6], p[7], fs); part = p[8];
        }
        void reset() { a1.reset(); a2.reset(); a3.reset(); b1.reset(); b2.reset(); env = 0; }
        inline double process (double x) { return part * a3.process (a2.process (a1.process (x))) + b2.process (b1.process (x)); }
        std::complex<double> at (double f, double fs) const
        {
            auto h = [&] (const Biquad& b) { const double w = 2 * kPi * f / fs; const auto z1 = std::polar (1.0, -w), z2 = z1 * z1;
                                              return (b.b0 + b.b1 * z1 + b.b2 * z2) / (1.0 + b.a1 * z1 + b.a2 * z2); };
            return part * h (a1) * h (a2) * h (a3) + h (b1) * h (b2);
        }
    };

    // loi d'une voie, constantes préparées une fois par changement de réglage
    struct Law
    {
        double k = 0, invT = 1, n = 1, p = 0;
        void set (const double* l)               // G, k, T, n, r
        {
            k = l[1]; invT = std::pow (10.0, -l[2] / 20.0); n = l[3]; p = l[4] / l[3];
        }
        // réduction du gain en népers (>= 0) pour un niveau e
        inline double reduction (double e) const
        {
            const double u = e * invT;
            return u < 0.01 ? 0.0 : p * std::log1p (std::pow (u, n));
        }
    };

    //------------------------------------------------------------------ moteur complet (stéréo, au taux suréchantillonné)
    struct Engine
    {
        Side sm[2], sh[2];
        double fs = 96000.0, aA = 1, aR = 0, aAH = 1, aRH = 0, gAH = 1, gRH = 0, aAmt = 0;
        double vH[2] {};                         // réduction HIGH lissée (népers, >= 0)
        double midAmt = 0, highAmt = 0, midSm = 0, highSm = 0;
        Law lawM, lawH;
        double fM = 1, fH = 1, gain = 1, gainT = 1;
        double lastMid = -1, lastHigh = -1;
        double link = 1.0;                       // 1 = détecteurs liés gauche / droite
        int coefCount = 0;
        std::complex<double> smAt5k {}, shAt14k {};
        double shownMid = 0, shownHigh = 0, shownLevel = 0;

        void prepare (double sampleRate)
        {
            fs = sampleRate;
            aA = 1.0 - std::exp (-1.0 / (kAttack * fs));
            aR = 1.0 - std::exp (-1.0 / (kRelease * fs));
            aAH = 1.0 - std::exp (-1.0 / (kAttackH * fs));  aRH = 1.0 - std::exp (-1.0 / (kReleaseH * fs));
            gAH = 1.0 - std::exp (-1.0 / (kGainAttH * fs)); gRH = 1.0 - std::exp (-1.0 / (kGainRelH * fs));
            vH[0] = vH[1] = 0;
            aAmt = 1.0 - std::exp (-1.0 / (0.02 * fs));
            for (int c = 0; c < 2; ++c) { sm[c].design (kSM, fs); sh[c].design (kSH, fs); sm[c].reset(); sh[c].reset(); }
            smAt5k = sm[0].at (5000, fs); shAt14k = sh[0].at (14000, fs);
            midSm = midAmt; highSm = highAmt; lastMid = lastHigh = -1; updateLaws(); gain = gainT; coefCount = 0;
        }

        void setAmounts (double m, double h) { midAmt = std::clamp (m, 0.0, 1.0); highAmt = std::clamp (h, 0.0, 1.0); }

        void updateLaws()
        {
            if (std::abs (midSm - lastMid) < 1.0e-6 && std::abs (highSm - lastHigh) < 1.0e-6) return;
            lastMid = midSm; lastHigh = highSm;
            double lm[5], lh[5]; lerp5 (kMidLaw, midSm, lm); lerp5 (kHighLaw, highSm, lh);
            lawM.set (lm); lawH.set (lh);
            fM = bilin3 (kFM, midSm, highSm); fH = bilin3 (kFH, midSm, highSm);
            gainT = dbToGain (lm[0] + lh[0] + bilin3 (kDG, midSm, highSm));
        }

        inline void process (double& l, double& r, int numCh)
        {
            midSm += (midAmt - midSm) * aAmt; highSm += (highAmt - highSm) * aAmt;
            if (++coefCount >= 32) { coefCount = 0; updateLaws(); }
            gain += (gainT - gain) * aAmt;

            double x[2] = { l, r }, ym[2] {}, yh[2] {};
            for (int c = 0; c < numCh; ++c)
            {
                ym[c] = sm[c].process (x[c]); yh[c] = sh[c].process (x[c]);
                const double am = std::abs (ym[c]), ah = std::abs (yh[c]);
                sm[c].env += (am - sm[c].env) * (am > sm[c].env ? aA : aR);
                sh[c].env += (ah - sh[c].env) * (ah > sh[c].env ? aAH : aRH);
            }
            double eM[2] = { sm[0].env, sm[1].env }, eH[2] = { sh[0].env, sh[1].env };
            if (numCh > 1 && link > 0.5) { eM[0] = eM[1] = std::max (eM[0], eM[1]); eH[0] = eH[1] = std::max (eH[0], eH[1]); }
            double cm = 0, ch = 0;
            for (int c = 0; c < numCh; ++c)
            {
                const bool same = c == 1 && link > 0.5;            // détecteurs liés : même gain à gauche et à droite
                if (lawM.k > 0.0 && ! same) cm = fM * lawM.k * std::exp (-lawM.reduction (eM[c] / kCalM));
                if (lawH.k > 0.0)
                {
                    if (same) vH[1] = vH[0];
                    else
                    {
                        const double v = lawH.reduction (eH[c] / kCalH);
                        vH[c] += (v - vH[c]) * (v > vH[c] ? gAH : gRH);
                        ch = fH * lawH.k * std::exp (-vH[c]);
                    }
                }
                x[c] = gain * (x[c] + cm * ym[c] + ch * yh[c]);
            }
            if (coefCount == 0)
            {
                shownMid  = gainToDb (std::abs (1.0 + cm * smAt5k));
                shownHigh = gainToDb (std::abs (1.0 + ch * shAt14k));
            }
            shownLevel = std::max (shownLevel, std::max (eH[0], numCh > 1 ? eH[1] : 0.0));
            l = x[0]; if (numCh > 1) r = x[1];
        }
    };
}
