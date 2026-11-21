#pragma once
#include <cmath>
#include <algorithm>

//==============================================================================
//  Breath (NINE HANDS | DSP) : moteur « air » dynamique, dans l'esprit de Fresh Air (Slate Digital)
//
//  Fresh Air est annoncé comme « inspiré d'un exciter à base de Dolby A modifié » et fait de « plusieurs traitements
//  parallèles ». Le « Dolby A trick » des studios : on n'utilise que l'encodeur, sans décodage, sur les bandes aiguës.
//  L'encodeur Dolby A ajoute au signal direct une voie latérale par bande : un compresseur / limiteur dont la sortie
//  plafonne à un seuil. Les détails faibles (souffle, attaques douces, queues de reverb, consonnes légères) sont
//  remontés jusqu'à +10 dB environ, les aigus forts (sifflantes, cymbales) presque pas : de la brillance sans dureté.
//  Les dépassements rapides de la voie latérale passent par un écrêteur doux (le « suppresseur de dépassements » à
//  diodes du Dolby), source d'harmoniques sur les attaques : c'est la part « exciter ».
//
//  Breath reprend ce schéma, en deux bandes comme les deux réglages de Fresh Air :
//   - MID AIR  : bande 3 - 9 kHz (bande 3 du Dolby A, à partir de 3 kHz, bornée en haut), présence ;
//   - HIGH AIR : bande au-dessus de 9 kHz (bande 4 du Dolby A), air ;
//  chacune = voie latérale dynamique (détection crête à deux relâchements, gain bas niveau jusqu'à +10 / +12 dB,
//  sortie plafonnée en douceur au seuil, écrêteur doux), plus une petite part statique (cloche large à 5 kHz, plateau
//  à 12 kHz) qui garde un peu d'air sur les passages forts. Tout tourne suréchantillonné (2x par défaut).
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

    //------------------------------------------------------------------ une bande « air » (voie latérale façon Dolby A)
    struct BandSpec
    {
        double attackMs, relFastMs, relSlowMs;
        double thresholdDb;         // plafond de la voie latérale (dBFS)
        double maxBoostDb;          // gain sur les détails faibles à 100 %
        double clipOver;            // marge de l'écrêteur doux au-dessus du plafond
    };

    // MID AIR : présence 3 - 9 kHz ; HIGH AIR : air au-dessus de 9 kHz (bandes 3 et 4 du Dolby A)
    constexpr double kXoLow = 3000.0, kXoHigh = 9000.0;
    inline const BandSpec& midSpec()  { static const BandSpec s { 2.0, 45.0, 420.0, -30.0, 10.0, 1.6 }; return s; }
    inline const BandSpec& highSpec() { static const BandSpec s { 1.0, 30.0, 300.0, -36.0, 12.0, 1.4 }; return s; }

    struct AirBand
    {
        BandSpec spec {};
        double envF[2] {}, envS[2] {};
        double aAtk = 0, aRelF = 0, aRelS = 0, aAtkS = 0;
        double T = 0.03, L = 0.05;
        double k = 0, kTarget = 0, kSm = 0;      // gain bas niveau de la voie latérale (lissé)

        void prepare (const BandSpec& s, double fs)
        {
            spec = s;
            for (int c = 0; c < 2; ++c) envF[c] = envS[c] = 0;
            aAtk  = 1.0 - std::exp (-1.0 / (s.attackMs * 0.001 * fs));
            aAtkS = 1.0 - std::exp (-1.0 / (12.0 * 0.001 * fs));
            aRelF = 1.0 - std::exp (-1.0 / (s.relFastMs * 0.001 * fs));
            aRelS = 1.0 - std::exp (-1.0 / (s.relSlowMs * 0.001 * fs));
            kSm   = 1.0 - std::exp (-1.0 / (0.02 * fs));
            T = dbToGain (s.thresholdDb);
            L = T * s.clipOver;
            k = kTarget;
        }

        // amount 0..1 -> gain bas niveau (en dB, linéaire avec le réglage)
        void setAmount (double a) { kTarget = dbToGain (spec.maxBoostDb * std::clamp (a, 0.0, 1.0)) - 1.0; }

        // détecteur crête à deux relâchements (rapide qui suit les syllabes, lent qui garde le niveau du programme)
        inline void detect (int c, double b)
        {
            const double r = std::abs (b);
            envF[c] += (r - envF[c]) * (r > envF[c] ? aAtk : aRelF);
            envS[c] += (r - envS[c]) * (r > envS[c] ? aAtkS : aRelS);
        }
        inline double env (int c) const { return std::max (envF[c], 0.82 * envS[c]); }

        // voie latérale : gain k au repos, sortie plafonnée en douceur à T, puis écrêteur doux (harmoniques sur les attaques)
        inline double side (double b, double e) const
        {
            if (k < 1.0e-6) return 0.0;
            const double u = k * e / T;
            const double s = b * (k / std::sqrt (1.0 + u * u));
            return L * std::tanh (s / L);
        }

        inline void smoothK() { k += (kTarget - k) * kSm; }
        double boostAt (double e) const { const double u = k * e / T; return gainToDb (1.0 + k / std::sqrt (1.0 + u * u)); }
    };

    //------------------------------------------------------------------ séparation en 3 bandes Linkwitz-Riley (24 dB/oct)
    // Les bandes d'un filtre Linkwitz-Riley sont en phase entre elles à toutes les fréquences : la voie latérale
    // s'ajoute au signal direct sans annulation aux fréquences de coupure (le direct devient un passe-tout, inaudible).
    struct Split3
    {
        Biquad lpA[2], lpB[2], hpA[2], hpB[2];   // coupure basse : LR4 = deux Butterworth 2e ordre
        Biquad mlA[2], mlB[2], mhA[2], mhB[2];   // coupure haute sur la partie haute
        Biquad apLow[2];                         // passe-tout LR4 de la coupure haute, pour aligner le grave
        void prepare (double fs)
        {
            const double q = 0.70710678;
            for (int c = 0; c < 2; ++c)
            {
                lpA[c].lowPass (kXoLow, q, fs);  lpB[c] = lpA[c];
                hpA[c].highPass (kXoLow, q, fs); hpB[c] = hpA[c];
                mlA[c].lowPass (kXoHigh, q, fs);  mlB[c] = mlA[c];
                mhA[c].highPass (kXoHigh, q, fs); mhB[c] = mhA[c];
                const double w = 2 * kPi * kXoHigh / fs, cw = std::cos (w), al = std::sin (w) / (2 * q);
                apLow[c].set (1 - al, -2 * cw, 1 + al, 1 + al, -2 * cw, 1 - al);
                for (auto* b : { &lpA[c], &lpB[c], &hpA[c], &hpB[c], &mlA[c], &mlB[c], &mhA[c], &mhB[c], &apLow[c] }) b->reset();
            }
        }
        inline void process (int c, double x, double& lo, double& mid, double& hi)
        {
            lo = apLow[c].process (lpB[c].process (lpA[c].process (x)));
            const double up = hpB[c].process (hpA[c].process (x));
            mid = mlB[c].process (mlA[c].process (up));
            hi  = mhB[c].process (mhA[c].process (up));
        }
    };

    //------------------------------------------------------------------ moteur complet (stéréo, au taux suréchantillonné)
    struct Engine
    {
        AirBand mid, high;
        Split3 split;
        Biquad midStatic[2], highStatic[2];
        double fs = 96000.0;
        double midAmt = 0, highAmt = 0, midSm = 0, highSm = 0, aAmt = 0;
        double link = 1.0;
        int coefCount = 0;
        double shownMid = 0, shownHigh = 0;      // gain apporté (dB) : maximum des canaux, pour l'affichage
        double shownLevel = 0;                   // niveau des aigus (> 3 kHz) vu par les détecteurs, pour l'écran

        void prepare (double sampleRate)
        {
            fs = sampleRate;
            mid.prepare (midSpec(), fs);
            high.prepare (highSpec(), fs);
            split.prepare (fs);
            aAmt = 1.0 - std::exp (-1.0 / (0.02 * fs));
            midSm = midAmt; highSm = highAmt;
            updateStatic();
            for (int c = 0; c < 2; ++c) { midStatic[c].reset(); highStatic[c].reset(); }
            coefCount = 0;
        }

        void setAmounts (double m, double h)
        {
            midAmt = std::clamp (m, 0.0, 1.0); highAmt = std::clamp (h, 0.0, 1.0);
            mid.setAmount (midAmt); high.setAmount (highAmt);
        }

        // part statique : cloche large +1,5 dB à 5 kHz, plateau +2,5 dB à 12 kHz (à 100 %)
        void updateStatic()
        {
            for (int c = 0; c < 2; ++c)
            {
                midStatic[c].peak (5000.0, 0.55, 1.5 * midSm, fs);
                highStatic[c].highShelf (std::min (12000.0, 0.42 * fs), 0.7, 2.5 * highSm, fs);
            }
        }

        inline void process (double& l, double& r, int numCh)
        {
            midSm += (midAmt - midSm) * aAmt; highSm += (highAmt - highSm) * aAmt;
            mid.smoothK(); high.smoothK();
            if (++coefCount >= 32) { coefCount = 0; updateStatic(); }

            double x[2] = { l, r }, lo[2], bm[2], bh[2];
            for (int c = 0; c < numCh; ++c)
            {
                split.process (c, x[c], lo[c], bm[c], bh[c]);
                mid.detect (c, bm[c]); high.detect (c, bh[c]);
            }
            double em[2], eh[2];
            for (int c = 0; c < numCh; ++c)
            {
                const int o = numCh > 1 ? 1 - c : c;
                em[c] = std::max (mid.env (c),  link * mid.env (o));      // liaison stéréo : l'image ne bouge pas
                eh[c] = std::max (high.env (c), link * high.env (o));
            }
            for (int c = 0; c < numCh; ++c)
            {
                double y = lo[c] + bm[c] + bh[c];                          // direct (passe-tout)
                y += mid.side (bm[c], em[c]) + high.side (bh[c], eh[c]);
                y = midStatic[c].process (y);
                y = highStatic[c].process (y);
                x[c] = y;
            }
            shownLevel = std::max (shownLevel, std::max (em[0], eh[0]));
            shownMid  = std::max (shownMid,  mid.boostAt (em[0]));
            shownHigh = std::max (shownHigh, high.boostAt (eh[0]));
            l = x[0]; if (numCh > 1) r = x[1];
        }
    };
}
