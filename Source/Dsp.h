#pragma once

// Blocs DSP de Grand-mère. Tout tourne à la fréquence interne, suréchantillonnée (176,4 à 192 kHz :
// ×4, ×2 ou ×1 selon la fréquence de l'hôte), sauf le ressort qui tourne à la fréquence de l'hôte.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "TablesVco.h"

namespace gm
{
constexpr float pi = 3.14159265358979f;

struct Rng
{
    uint32_t s = 0x9E3779B9u;
    float next() // -1..1
    {
        s ^= s << 13; s ^= s >> 17; s ^= s << 5;
        return (float) s * 4.6566129e-10f - 1.0f;
    }
};

inline float polyBlep (float t, float dt)
{
    if (t < dt)        { t /= dt;               return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt;   return t * t + t + t + 1.0f; }
    return 0.0f;
}

enum class Wave { Triangle, Saw, Square, Narrow };

// Oscillateur à accumulateur de phase.
//
// Deux jeux de formes partagent l'accumulateur :
// - Formes du circuit (circuit = true, Grand-mère depuis la 0.5) : triangle et scie lus dans des tables
//   tirées de la simulation SPICE de l'oscillateur d'origine, au composant près (docs/spice/simvco.py,
//   simvco_tables.py et tablesvco.py ; relevé dans docs/releve-vco.md). Une table par octave, limitée
//   sous 20 kHz, fondue avec la suivante selon la fréquence : la forme s'arrondit dans l'aigu comme
//   celle du circuit (C59 ralentit la chute de la scie, l'OTA arrondit les pointes). Carré et impulsion :
//   comparateur à hystérésis U55-D, fronts francs (PolyBLEP), niveau et rapport cyclique du circuit,
//   puis le couplage C58 (passe-haut d'environ 7,8 Hz) qui penche les plateaux. Le signe est celui
//   d'après le mélangeur d'origine, qui inverse (la scie monte).
// - Formes idéales (circuit = false, Reine Mère) : triangle mathématique, scie et impulsions PolyBLEP.
struct Osc
{
    float phase = 0.0f, dt = 0.0f;
    bool wrapped = false;
    bool circuit = false;  // Grand-mère : formes du circuit ; Reine Mère (même Dsp.h) : formes idéales
    float f0 = 440.0f;     // fréquence jouée, pour choisir la table (formes du circuit)
    float hpX = 0.0f, hpY = 0.0f; // couplage C58 des impulsions (formes du circuit)

    static float lisTable (const float (&t)[vco::nbTables][vco::tableSize], float f, float ph)
    {
        const float x = std::clamp (std::log2 (std::max (f, 1.0f) / vco::freqBase), 0.0f,
                                    (float) (vco::nbTables - 1));
        const int i = std::min ((int) x, vco::nbTables - 2);
        const float fr = x - (float) i;
        const float p = ph * (float) vco::tableSize;
        const int k = (int) p % vco::tableSize, k1 = (k + 1) % vco::tableSize;
        const float u = p - std::floor (p);
        const float a = t[i][k] + u * (t[i][k1] - t[i][k]);
        const float b = t[i + 1][k] + u * (t[i + 1][k1] - t[i + 1][k]);
        return a + fr * (b - a);
    }

    float formeCircuit (Wave w, float pwmOffset)
    {
        if (w == Wave::Triangle) return lisTable (vco::tri, f0, phase);
        if (w == Wave::Saw)      return lisTable (vco::saw, f0, phase);
        const bool carre = (w == Wave::Square);
        const float h = 0.5f * (carre ? vco::carreCrete : vco::etroitCrete);
        const float bas = std::clamp ((carre ? vco::carreBas : vco::etroitBas) + pwmOffset, 0.03f, 0.97f);
        // bas d'abord, puis haut
        float p = phase < bas ? 1.0f : -1.0f;
        p += polyBlep (phase, dt);
        float t2 = phase - bas; if (t2 < 0.0f) t2 += 1.0f;
        p -= polyBlep (t2, dt);
        const float x = -h * p;
        // passe-haut d'un pôle : C58 vers l'entrée du mélangeur
        const float fsInt = dt > 0.0f ? f0 / dt : 192000.0f;
        const float r = std::exp (-2.0f * pi * vco::couplageHz / fsInt);
        hpY = r * (hpY + x - hpX);
        hpX = x;
        return hpY;
    }

    float formeIdeale (Wave w, float pwmOffset) const
    {
        switch (w)
        {
            case Wave::Triangle: return 1.0f - 4.0f * std::abs (phase - 0.5f);
            case Wave::Saw:      return 2.0f * phase - 1.0f - polyBlep (phase, dt);
            case Wave::Square:
            case Wave::Narrow:
            {
                const float base = (w == Wave::Square) ? 0.5f : 0.17f;
                const float pw = std::clamp (base + pwmOffset, 0.03f, 0.97f);
                float out = phase < pw ? 1.0f : -1.0f;
                out += polyBlep (phase, dt);
                float t2 = phase - pw; if (t2 < 0.0f) t2 += 1.0f;
                out -= polyBlep (t2, dt);
                return out - (2.0f * pw - 1.0f); // retire la composante continue
            }
        }
        return 0.0f;
    }

    float tick (Wave w, float pwmOffset)
    {
        const float out = circuit ? formeCircuit (w, pwmOffset) : formeIdeale (w, pwmOffset);
        phase += dt;
        wrapped = phase >= 1.0f;
        if (wrapped) phase -= 1.0f;
        return out;
    }
};

// Filtre en échelle 4 pôles (-24 dB/oct) du 904A, tiré du circuit (docs/spice/sim904a.py, schéma
// d'origine n° 1149) et tenu face à ce SPICE (novembre 2026).
//
// Le circuit : une paire d'entrée (Q7/Q8, R45 47 Ω entre émetteurs) sous quatre étages de paires
// (Q9-Q16) dont les émetteurs portent les condensateurs. D'après la loi exponentielle des
// transistors et le bilan des courants à chaque nœud, la tension x_k aux bornes du condensateur k
// suit
//     2 C_k dx_k/dt = E_k (γ_(k-1) u_(k-1) − u_k),   u_k = tanh(x_k / 2Vt_k)
// où E_k est le courant de l'étage k : celui de l'étage du dessous, diminué de ses courants de base.
// La paire d'entrée voit D = GIN · entrée − k · sortie derrière ses chutes série (R45, RE, et RB
// face aux courants de base) : D / 2Vt = z + β tanh z, u_0 = tanh z.
//
// Ce que ça apporte par rapport à une échelle de tanh :
//  - l'attaque réelle : 1 V à l'entrée met la paire d'entrée à 1,4 fois 2Vt (saturation franche,
//    5e harmonique, respiration de la résonance avec le niveau) ;
//  - l'accord qui dépend du courant : chaque étage perd ses courants de base (fuite base-émetteur
//    comprise), le gain des transistors se tasse à fort courant (IKF), les jonctions ajoutent leurs
//    capacités ;
//  - la paire d'entrée qui se linéarise dans l'aigu (R45) : la résonance y baisse.
// Ces grandeurs ne dépendent que du courant de coupure : elles sont calculées une fois, au
// modèle de Gummel-Poon du transistor (paire équilibrée), dans une table indexée par la coupure.
//
// La boucle est résolue sans retard : intégration trapézoïdale (TPT), Newton sur les cinq
// inconnues (z, x1..x4) ; le jacobien est bidiagonal plus la contre-réaction, il se ramène à une
// équation à une inconnue.
//
// Réglage choisi à l'oreille le 2026-11-12 (le circuit plutôt que la presse) : le 904A seul, avec
// le couplage du circuit (10 µF sur 680 Ω, 23 Hz) en sortie comme dans la boucle. L'auto-oscillation
// monte vers 200 Hz puis s'éteint dessous (k = 4,6), et s'arrête vers 6 kHz, comme sur le SPICE.
// Seul écart gardé : pas de fondu à l'entrée (la régénération s'ajoute).
// Imperfections fixes, celles du SPICE : condensateurs à ±2 %, paire d'entrée décalée (Is de Q7
// +5 %, d'où les harmoniques paires).
// k = 4 : auto-oscillation (k = régénération × GIN × GOUT, comme le calage de Grand-mère).
struct Transistor
{
    double is, bf, ise, ne, vaf, ikf, rb, re, cje, vje, mje, cjc, vjc, mjc, tf;
};

// 2N3392, le transistor d'origine du 904A : gain d'après la fiche du MPS3392 (hFE 150 à 300 à 2 mA,
// Cob ≤ 3,5 pF), valeurs génériques ailleurs (carte Q2N3392 d'une bibliothèque SPICE).
inline constexpr Transistor q2N3392 { 5.0e-15, 212.0, 1.0e-14, 1.5, 100.0, 0.1, 10.0, 0.5,
                                      4.5e-12, 0.75, 0.33, 3.5e-12, 0.75, 0.33, 0.4e-9 };
// 2N3904 (carte du fabricant), celle de sim904a.py.
inline constexpr Transistor q2N3904 { 6.734e-15, 416.4, 6.734e-15, 1.259, 74.03, 66.78e-3, 10.0, 0.0,
                                      4.493e-12, 0.75, 0.2593, 3.638e-12, 0.75, 0.3085, 301.2e-12 };

struct Ladder
{
    // ---- le circuit (sim904a.py) ----
    static constexpr double C = 0.075e-6;      // condensateurs de gamme
    static constexpr double GIN = 0.071;       // V différentiels aux bases d'attaque par V d'entrée
    static constexpr double R45 = 23.5;        // chaque moitié de R45 (47 Ω entre émetteurs)
    static constexpr double VT27 = 0.02585;    // convention du SPICE : fc = I / (8 π C VT27)
    static constexpr double VT = 0.0256926;    // 25 °C
    static constexpr double coupleSortieHz = 1.0 / (2.0 * 3.14159265358979 * 680.0 * 10.0e-6);

    // ---- réglages ----
    Transistor q = q2N3392;
    bool ecarts = true;          // condensateurs à ±2 % et Is de Q7 +5 %
    bool coupleSortie = true;    // le couplage de sortie à 23 Hz
    int iterations = 2;          // pas de Newton par échantillon
    // Deux écarts voulus au 904A, d'après ce que la presse dit de la machine (« résonance tenue sur
    // toute la plage », « auto-oscillation juste sur tout le clavier ») ; tous deux à false = le 904A
    // seul, retenu à l'écoute (true = la version « machine », écartée) :
    //  - resonanceTenue : au-dessus de 1 kHz, la régénération compense la paire d'entrée qui se linéarise
    //    dans l'aigu (R45), sans quoi l'auto-oscillation s'arrête vers 6 kHz ;
    //  - accordJuste : la vitesse moyenne des quatre étages suit la coupure demandée ; restent les
    //    écarts entre étages (condensateurs, courants de base d'un étage à l'autre).
    bool resonanceTenue = false;
    bool accordJuste = false;
    static constexpr float ecartsC[4] { 0.02f, -0.015f, 0.01f, -0.02f };

    // ---- table des grandeurs de polarisation, indexée par la coupure ----
    static constexpr int octMin = -17, octMax = 3, parOct = 8;
    static constexpr int nTab = (octMax - octMin) * parOct + 1;
    struct Biais
    {
        float r[4];    // vitesse de chaque étage / vitesse nominale (courant, capacités, Vt)
        float gam[4];  // gain du courant transmis à l'étage k par la paire du dessous
        float beta;    // chute série de la paire d'entrée, en 2Vt par unité de tanh
        float inS;     // entrée (0,5 = 1 V) → D / 2Vt
        float kS;      // 1 V de x4 → D / 2Vt
        float vt4;     // 2Vt de l'étage 4 : v4 → x4 en volts
        float dlt;     // décalage de la paire d'entrée, en 2Vt
        float pad[3];
    };
    Biais tab[nTab] {};

    // ---- état ----
    float s[4] {}, v[4] {}, z = 0.0f;
    float lpB = 0.0f, gB = 0.0f;     // couplage de la boucle (passe-bas à soustraire), volts
    float lpS = 0.0f, gS = 0.0f;     // couplage de sortie
    float fsKeep = 48000.0f;

    // ------------------------------------------------------------------------------------------
    // Le transistor en Gummel-Poon, en direct : courants et pentes à Vbe, Vbc donnés.
    struct Point { double ie, ic, ib, gie, gic, gib, vbe; };

    static Point jonction (const Transistor& t, double vbe, double vbc)
    {
        const double ef = std::exp (vbe / VT);
        const double If = t.is * (ef - 1.0);
        const double q1 = 1.0 / (1.0 - vbc / t.vaf);
        const double sq = std::sqrt (1.0 + 4.0 * If / t.ikf);
        const double qb = q1 * 0.5 * (1.0 + sq);
        const double ic = If / qb;
        const double en = std::exp (vbe / (t.ne * VT));
        const double ib = If / t.bf + t.ise * (en - 1.0);
        const double dIf = t.is * ef / VT;
        const double dqb = q1 * dIf / (t.ikf * sq);
        const double gic = (dIf * qb - If * dqb) / (qb * qb);
        const double gib = dIf / t.bf + t.ise * en / (t.ne * VT);
        return { ic + ib, ic, ib, gic + gib, gic, gib, vbe };
    }

    // le transistor qui porte un courant d'émetteur donné
    static Point parEmetteur (const Transistor& t, double ie, double vbc)
    {
        double vbe = VT * std::log (ie / t.is + 1.0);
        for (int i = 0; i < 60; ++i)
        {
            const Point pt = jonction (t, vbe, vbc);
            const double dv = (pt.ie - ie) / pt.gie;
            vbe -= dv;
            if (std::abs (dv) < 1.0e-13) break;
        }
        return jonction (t, vbe, vbc);
    }

    static double capJonction (double c0, double vj, double m, double v)
    {
        constexpr double fc = 0.5;
        if (v < fc * vj) return c0 * std::pow (1.0 - v / vj, -m);
        return c0 * std::pow (1.0 - fc, -(1.0 + m)) * (1.0 - fc * (1.0 + m) + m * v / vj);
    }

    // les grandeurs de polarisation à la coupure nominale fc
    Biais biais (double fc) const
    {
        const double i0 = fc * 8.0 * 3.14159265358979 * C * VT27;
        // tensions de base : chaîne 680/220/220/220/68 Ω depuis +12 V ; bases d'attaque à +3,72 V
        constexpr double ich = 12.0 / 1408.0;
        const double vb[5] { 3.72, 680.0 * ich, 900.0 * ich, 1120.0 * ich, 1340.0 * ich };
        double vbe[5] { 0.6, 0.6, 0.6, 0.6, 0.6 };
        Point pt[5] {};
        double e[5] {};
        for (int passe = 0; passe < 2; ++passe)
        {
            double ie = i0;
            for (int j = 0; j < 5; ++j)
            {
                const double vc = j < 4 ? vb[j + 1] - vbe[j + 1] : 12.0;
                e[j] = ie;
                pt[j] = parEmetteur (q, std::max (0.5 * ie, 1.0e-15), vb[j] - vc);
                ie = 2.0 * pt[j].ic;
            }
            for (int j = 0; j < 5; ++j) vbe[j] = pt[j].vbe;
        }
        Biais b {};
        // paire d'entrée (j = 0)
        const double vt0 = 0.5 * e[0] / pt[0].gie;
        const double b0 = (R45 + q.re + q.rb * pt[0].gib / pt[0].gie) * e[0];
        b.beta = (float) (b0 / (2.0 * vt0));
        b.inS = (float) (2.0 * GIN / (2.0 * vt0));
        b.kS = (float) (1.0 / (2.0 * vt0));
        b.dlt = ecarts ? (float) (VT * std::log (1.05) / (2.0 * vt0)) : 0.0f;
        double cmuBas = capJonction (q.cjc, q.vjc, q.mjc, vb[0] - (vb[1] - vbe[1]));
        // étages (j = 1..4) : la paire dont les émetteurs portent le condensateur j
        for (int j = 1; j <= 4; ++j)
        {
            const Point& t = pt[j];
            const Point& d = pt[j - 1];
            const double vte = 0.5 * e[j] / t.gie;
            const double bj = (q.re + q.rb * t.gib / t.gie) * e[j];
            const double vtp = vte + 0.5 * bj;                       // chute série repliée dans Vt
            const double cpi = capJonction (q.cje, q.vje, q.mje, t.vbe) + q.tf * t.gic;
            const double ck = C * (1.0 + (ecarts ? ecartsC[j - 1] : 0.0f)) + 0.5 * (cpi + cmuBas);
            b.r[j - 1] = (float) ((e[j] / i0) * (C / ck) * (VT27 / vtp));
            b.gam[j - 1] = (float) ((d.gic / d.gie) / (d.ic / d.ie)); // pente / rapport statique
            if (j == 4) b.vt4 = (float) (2.0 * vtp);
            const double vc = j < 4 ? vb[j + 1] - vbe[j + 1] : 12.0;
            cmuBas = capJonction (q.cjc, q.vjc, q.mjc, vb[j] - vc);
        }
        if (accordJuste)
        {
            const double moy = std::pow ((double) b.r[0] * b.r[1] * b.r[2] * b.r[3], 0.25);
            for (float& r : b.r) r = (float) (r / moy);
        }
        return b;
    }

    void prepare (float fs, float couplingHz = (float) coupleSortieHz)
    {
        fsKeep = fs;
        // résonance tenue : jusqu'à 1 kHz le 904A tel quel ; au-dessus, la régénération rattrape ce que
        // la paire d'entrée perd en se linéarisant, pour garder le gain de boucle de 1 kHz
        // (jusqu'à 20 kHz, la plage de la machine : au-delà, la résonance retombe comme sur le 904A)
        const float betaRef = biais (1000.0).beta, betaMax = biais (20000.0).beta;
        for (int i = 0; i < nTab; ++i)
        {
            const double g = std::ldexp (1.0 + (i % parOct) / (double) parOct, octMin + i / parOct);
            const double fc = std::atan (g) * fs / 3.14159265358979;
            tab[i] = biais (fc);
            if (resonanceTenue)
                tab[i].kS *= std::clamp ((1.0f + tab[i].beta) / (1.0f + betaRef), 1.0f, (1.0f + betaMax) / (1.0f + betaRef));
        }
        const float g1 = std::tan (pi * couplingHz / fs);
        gB = g1 / (1.0f + g1);
        const float g2 = std::tan (pi * (float) coupleSortieHz / fs);
        gS = g2 / (1.0f + g2);
        reset();
    }

    // au repos, au point de fonctionnement du circuit (le décalage de la paire d'entrée charge un peu
    // les condensateurs) : pas de bosse au démarrage
    void reset()
    {
        Biais b;
        lire (std::tan (pi * 1000.0f / fsKeep), b);
        float zz = 0.0f;
        for (int i = 0; i < 8; ++i)
        {
            const float t = std::tanh (zz);
            zz -= (zz + b.beta * t + b.dlt) / (1.0f + b.beta * (1.0f - t * t));
        }
        z = zz;
        float u = std::tanh (zz);
        for (int i = 0; i < 4; ++i)
        {
            v[i] = s[i] = std::atanh (u * (b.gam[i] - (b.gam[i] - 1.0f) * u * u));
            u = std::tanh (v[i]);
        }
        lpB = lpS = b.vt4 * v[3];
    }

    // la table à g = tan(π fc / fs) : interpolée entre ses points, placés à 2^e (1 + j/8)
    void lire (float g, Biais& b) const
    {
        uint32_t bits;
        std::memcpy (&bits, &g, 4);
        const int e = (int) ((bits >> 23) & 0xFF) - 127;
        float pos = (float) ((e - octMin) * parOct) + (float) (bits & 0x7FFFFF) * ((float) parOct / 8388608.0f);
        pos = std::clamp (pos, 0.0f, (float) (nTab - 1) - 1.0e-3f);
        const int i = (int) pos;
        const float f = pos - (float) i;
        const float* a = &tab[i].r[0];
        const float* c = &tab[i + 1].r[0];
        float* o = &b.r[0];
        for (int n = 0; n < 13; ++n) o[n] = a[n] + f * (c[n] - a[n]);
    }

    // Une échelle seule (Grand-mère, Reine Mère en SÉRIE) : le code d'origine, tel quel. processN<1> fait
    // le même calcul au bit près, mais le compilateur en tirait un code 2 % plus lent (mesuré au banc).
    float process (float x, float g, float k)
    {
        // au-delà de 0,4 fois la fréquence de calcul (77 kHz à 192 kHz), la boucle saturée se mettrait
        // à sonner à la fréquence de Nyquist (limite de l'intégration trapézoïdale) : on s'y arrête,
        // c'est bien au-dessus de ce qui s'entend
        g = std::min (g, 3.0776835f); // tan(0,4 π)
        Biais b;
        lire (g, b);
        float gk[4];
        for (int i = 0; i < 4; ++i) gk[i] = g * b.r[i];
        // D/2Vt − décalage = d0 − cf · v4 (la contre-réaction traverse le couplage de la boucle)
        const float kh = k * b.kS * (1.0f - gB);
        const float cf = kh * b.vt4;
        const float d0 = b.inS * x + kh * lpB - b.dlt;

        float zz = z, vv[4] = { v[0], v[1], v[2], v[3] };
        float a[4], bb[4];
        for (int it = 0; it < iterations; ++it)
        {
            // chaque tanh remplacée par sa tangente au point courant : tanh(w) ≈ dt·w + ct
            const float tz = std::tanh (zz), dz = 1.0f - tz * tz, cz = tz - dz * zz;
            // le courant transmis à l'étage du dessus : pente γ au repos, tout le courant quand une
            // seule moitié conduit, Γ(u) = u (γ − (γ − 1) u²)
            float tin, cin;
            {
                const float gm1 = b.gam[0] - 1.0f, p = tz * (b.gam[0] - gm1 * tz * tz);
                tin = (b.gam[0] - 3.0f * gm1 * tz * tz) * dz;
                cin = p - tin * zz;
            }
            float A = 1.0f, B = 0.0f;
            for (int i = 0; i < 4; ++i)
            {
                const float t = std::tanh (vv[i]), dt = 1.0f - t * t, ct = t - dt * vv[i];
                const float den = 1.0f / (1.0f + gk[i] * dt);
                a[i] = gk[i] * tin * den;
                bb[i] = (s[i] + gk[i] * (cin - ct)) * den;
                A *= a[i];
                B = B * a[i] + bb[i];
                if (i < 3)
                {
                    const float gm1 = b.gam[i + 1] - 1.0f, p = t * (b.gam[i + 1] - gm1 * t * t);
                    tin = (b.gam[i + 1] - 3.0f * gm1 * t * t) * dt;
                    cin = p - tin * vv[i];
                }
            }
            // paire d'entrée : z + β (dz z + cz) = d0 − cf (A z + B)
            zz = (d0 - cf * B - b.beta * cz) / (1.0f + b.beta * dz + cf * A);
            float w = zz;
            for (int i = 0; i < 4; ++i) { w = a[i] * w + bb[i]; vv[i] = w; }
        }

        for (int i = 0; i < 4; ++i) { s[i] = 2.0f * vv[i] - s[i]; v[i] = vv[i]; }
        z = zz;
        const float x4 = b.vt4 * vv[3];
        lpB += 2.0f * (x4 - lpB) * gB;
        float y = x4;
        if (coupleSortie)
        {
            const float h = (x4 - lpS) * gS;
            y = x4 - (lpS + h);
            lpS += 2.0f * h;
        }
        return y * (float) (0.5 / GIN);
    }

    // Deux échelles indépendantes (Reine Mère en STÉRÉO ou en PARALLÈLE) calculées ensemble : chacune
    // subit exactement les mêmes opérations, dans le même ordre, que si elle était seule (identique au bit
    // près), mais leurs deux chaînes de calcul (Newton, tanh) s'entrelacent et le processeur les mène de front.
    static void processPair (Ladder& l1, float x1, float g1, float k1, float& y1,
                             Ladder& l2, float x2, float g2, float k2, float& y2)
    {
        Ladder* l[2] { &l1, &l2 };
        const float x[2] { x1, x2 }, g[2] { g1, g2 }, k[2] { k1, k2 };
        float y[2];
        processN<2> (l, x, g, k, y);
        y1 = y[0];
        y2 = y[1];
    }

    // Le calcul d'un pas pour N échelles à la fois, recopié de process() (mêmes expressions, même ordre).
    template <int N>
    static void processN (Ladder* const* L, const float* xIn, const float* gIn, const float* kIn, float* out)
    {
        float gk[N][4], kh[N], cf[N], d0[N], zz[N], vv[N][4], a[N][4], bb[N][4];
        Biais b[N];
        for (int l = 0; l < N; ++l)
        {
            const Ladder& q = *L[l];
            // au-delà de 0,4 fois la fréquence de calcul (77 kHz à 192 kHz), la boucle saturée se mettrait
            // à sonner à la fréquence de Nyquist (limite de l'intégration trapézoïdale) : on s'y arrête,
            // c'est bien au-dessus de ce qui s'entend
            const float g = std::min (gIn[l], 3.0776835f); // tan(0,4 π)
            q.lire (g, b[l]);
            for (int i = 0; i < 4; ++i) gk[l][i] = g * b[l].r[i];
            // D/2Vt − décalage = d0 − cf · v4 (la contre-réaction traverse le couplage de la boucle)
            kh[l] = kIn[l] * b[l].kS * (1.0f - q.gB);
            cf[l] = kh[l] * b[l].vt4;
            d0[l] = b[l].inS * xIn[l] + kh[l] * q.lpB - b[l].dlt;
            zz[l] = q.z;
            for (int i = 0; i < 4; ++i) vv[l][i] = q.v[i];
        }

        const int iterations = L[0]->iterations;
        for (int it = 0; it < iterations; ++it)
        {
            float dz[N], cz[N], tin[N], cin[N], A[N], B[N];
            for (int l = 0; l < N; ++l)
            {
                // chaque tanh remplacée par sa tangente au point courant : tanh(w) ≈ dt·w + ct
                const float tz = std::tanh (zz[l]);
                dz[l] = 1.0f - tz * tz;
                cz[l] = tz - dz[l] * zz[l];
                // le courant transmis à l'étage du dessus : pente γ au repos, tout le courant quand une
                // seule moitié conduit, Γ(u) = u (γ − (γ − 1) u²)
                const float gm1 = b[l].gam[0] - 1.0f, p = tz * (b[l].gam[0] - gm1 * tz * tz);
                tin[l] = (b[l].gam[0] - 3.0f * gm1 * tz * tz) * dz[l];
                cin[l] = p - tin[l] * zz[l];
                A[l] = 1.0f;
                B[l] = 0.0f;
            }
            for (int i = 0; i < 4; ++i)
                for (int l = 0; l < N; ++l)
                {
                    const float t = std::tanh (vv[l][i]), dt = 1.0f - t * t, ct = t - dt * vv[l][i];
                    const float den = 1.0f / (1.0f + gk[l][i] * dt);
                    a[l][i] = gk[l][i] * tin[l] * den;
                    bb[l][i] = (L[l]->s[i] + gk[l][i] * (cin[l] - ct)) * den;
                    A[l] *= a[l][i];
                    B[l] = B[l] * a[l][i] + bb[l][i];
                    if (i < 3)
                    {
                        const float gm1 = b[l].gam[i + 1] - 1.0f, p = t * (b[l].gam[i + 1] - gm1 * t * t);
                        tin[l] = (b[l].gam[i + 1] - 3.0f * gm1 * t * t) * dt;
                        cin[l] = p - tin[l] * vv[l][i];
                    }
                }
            for (int l = 0; l < N; ++l)
            {
                // paire d'entrée : z + β (dz z + cz) = d0 − cf (A z + B)
                zz[l] = (d0[l] - cf[l] * B[l] - b[l].beta * cz[l]) / (1.0f + b[l].beta * dz[l] + cf[l] * A[l]);
                float w = zz[l];
                for (int i = 0; i < 4; ++i) { w = a[l][i] * w + bb[l][i]; vv[l][i] = w; }
            }
        }

        for (int l = 0; l < N; ++l)
        {
            Ladder& q = *L[l];
            for (int i = 0; i < 4; ++i) { q.s[i] = 2.0f * vv[l][i] - q.s[i]; q.v[i] = vv[l][i]; }
            q.z = zz[l];
            const float x4 = b[l].vt4 * vv[l][3];
            q.lpB += 2.0f * (x4 - q.lpB) * q.gB;
            float y = x4;
            if (q.coupleSortie)
            {
                const float h = (x4 - q.lpS) * q.gS;
                y = x4 - (q.lpS + h);
                q.lpS += 2.0f * h;
            }
            out[l] = y * (float) (0.5 / GIN);
        }
    }
};

// VCA d'après le 902 (manuel de service du système modulaire, dessin 993-041813 ; relevé et
// simulation dans le papier de recherche, partie 902), réduit à ses deux
// paires différentielles :
//  - l'étage d'entrée Q6/Q7 : diviseur 8,2 k / 1 k (÷ 9,2), R30 1 kΩ entre émetteurs, 0,54 mA par
//    côté (10 kΩ vers −6 V) ; il rend un courant différentiel, mis en tension sur 2 × 112,5 Ω ;
//  - la paire commandée Q8/Q9 : 25 Ω d'émetteur par côté (100 Ω entre émetteurs ∥ ajustable de 100 Ω),
//    courant de queue I de 0 à 2,2 mA, donné par la commande.
// Chaque paire suit u = 2Vt·w + R·I·tanh(w), sortie ∝ I·tanh(w) : résolu par Newton sur w.
// Ce que ça rend, sans rien caler à la main (contrôlé face à sim902) :
//  - LIN : à mi-courant −3,4 dB (SPICE −3,3) au lieu de −6, au quart −7,8 (SPICE −7,5) : la
//    compression en haut de course vient des 25 Ω, qui pèsent autant que la paire à plein courant ;
//  - EXP : 13,1 dB/V en bas, −3,8 dB au premier demi-volt (SPICE −3,7) ;
//  - un H3 qui monte quand le VCA se ferme (la contre-réaction d'émetteur s'efface avec le courant) ;
//  - un H2 et une petite marche continue à l'ouverture (le « bruit sourd ») si la paire est
//    déséquilibrée.
// Hypothèses, faute de schéma de la machine :
//  - « attaque » : 1,0 du plugin (5 V) arrive à 1,1 V crête au 902 (0 dBu, son niveau d'essai) —
//    la machine a dû adapter ses niveaux modulaires ; c'est le réglage à caler sur une mesure ;
//  - EXP : la course 0..1 de la commande vaut 6 V (de −6 V, tout coupé, à 0 V, plein gain), comme la
//    commande fixe du 902 ; pas de zone morte en LIN (l'ajustable du 902 la supprime) ;
//  - déséquilibre : Is de Q8 +1 % (un 902 réglé, pas parfait).
struct Vca902
{
    enum Loi { Ideale = 0, Lineaire = 1, Exponentielle = 2 };
    int loi = Ideale;

    static constexpr float VT = 0.02585f;
    static constexpr float attaque = 1.1f;               // volts au 902 pour 1,0 du plugin
    static constexpr float diviseur = 1.0f / 9.2f;       // R33 8,2 k / R34 1 k
    static constexpr float rIn = 1000.0f * 0.54e-3f;     // R30 × courant d'un côté (V)
    static constexpr float vdMax = 2.0f * 112.5f * 0.54e-3f; // tension différentielle à pleine déviation
    static constexpr float iMax = 2.2e-3f;               // courant de queue à plein gain
    static constexpr float re = 25.0f;                   // Ω d'émetteur par côté, paire commandée
    static constexpr float expDbParV = 13.1f, expCourseV = 6.0f;
    float desequilibre = 0.01f;                          // Is de Q8 / Is de Q9 − 1

    float w1 = 0.0f, w2 = 0.0f; // états de Newton (départ = solution précédente)
    float desequilibreVu = -1.0f, decalage = 0.0f; // VT·ln(1 + déséquilibre), calculé une fois

    // u = 2Vt w + r tanh(w), w cherché
    static float resout (float u, float r, float& w)
    {
        for (int it = 0; it < 3; ++it)
        {
            const float t = std::tanh (w);
            const float f = 2.0f * VT * w + r * t - u;
            w -= f / (2.0f * VT + r * (1.0f - t * t));
        }
        return std::tanh (w);
    }

    // courant de queue (normalisé à iMax) pour une commande 0..1 (au-delà de 1 : au-delà du plein gain)
    float courant (float c) const
    {
        c = std::max (0.0f, c);
        if (loi == Lineaire) return c;
        const float k = expDbParV * expCourseV / 20.0f * 2.30258509f; // ln du rapport sur toute la course
        const float plancher = std::exp (-k);
        return (std::exp (k * (std::min (c, 1.25f) - 1.0f)) - plancher) / (1.0f - plancher);
    }

    float process (float x, float commande)
    {
        if (loi == Ideale) return x * commande;
        const float i = iMax * courant (commande);
        const float y = resout (attaque * x * diviseur, rIn, w1);           // étage d'entrée
        if (desequilibre != desequilibreVu) { desequilibreVu = desequilibre; decalage = VT * std::log1p (desequilibre); }
        const float vd = vdMax * y + decalage;                               // + décalage de Q8/Q9
        const float xo = resout (vd, re * i, w2);                            // paire commandée
        // gain petit signal à plein courant ramené à 1
        constexpr float g0 = (iMax / (2.0f * VT + re * iMax)) * vdMax * diviseur / (2.0f * VT + rIn);
        return i * xo / (g0 * attaque);
    }

    void reset() { w1 = w2 = 0.0f; }
};

// Passe-haut 1 pôle (-6 dB/oct), le filtre statique des utilitaires.
struct OnePoleHP
{
    float s = 0.0f;
    float process (float x, float g)
    {
        const float G = g / (1.0f + g);
        const float v = (x - s) * G;
        const float lp = v + s;
        s = lp + v;
        return x - lp;
    }
};

// Enveloppe ADSR à courbes de condensateur : l'attaque vise au-delà de 1 et s'arrête à 1,
// comme sur les enveloppes analogiques d'origine. Elle vise 1,9 fois la crête : le schéma du 911
// donne 1,86 à 2,0 (manuel de service du système modulaire ; papier de recherche, partie 911).
struct Adsr
{
    enum Stage { Idle, Attack, Decay, Sustain, Release } stage = Idle;
    float v = 0.0f;
    float aCoef = 0.0f, dCoef = 0.0f, rCoef = 0.0f, sustain = 1.0f;

    static float coef (float seconds, float fs, float ratio)
    {
        return std::exp (-ratio / std::max (seconds * fs, 1.0f));
    }

    void set (float a, float d, float s, float r, float fs)
    {
        aCoef = coef (a, fs, 0.7472f); // ln(1,9 / 0,9) : atteint 1 en a secondes
        dCoef = coef (d, fs, 4.6f);
        rCoef = coef (r, fs, 4.6f);
        sustain = s;
    }

    void gateOn()  { stage = Attack; }
    void gateOff() { if (stage != Idle) stage = Release; }

    float tick()
    {
        switch (stage)
        {
            case Attack:
                v = 1.9f + (v - 1.9f) * aCoef;
                if (v >= 1.0f) { v = 1.0f; stage = Decay; }
                break;
            case Decay:
                v = sustain + (v - sustain) * dCoef;
                if (std::abs (v - sustain) < 1.0e-4f) stage = Sustain;
                break;
            case Sustain: v = sustain; break;
            case Release:
                v *= rCoef;
                if (v < 1.0e-5f) { v = 0.0f; stage = Idle; }
                break;
            case Idle: break;
        }
        return v;
    }
};

enum class LfoWave { Sine, Saw, Ramp, Square };

struct Lfo
{
    float phase = 0.0f;
    float sh = 0.0f;
    Rng rng { 0xA5A5F00Du };

    void restart() // prise SYNC IN : remet l'onde au début et rééchantillonne le bruit
    {
        phase = 0.0f;
        sh = rng.next();
    }

    // ecoute = false : personne ne lit la sortie (elle serait multipliée par zéro), le sinus n'est pas
    // calculé ; la phase et l'échantillonneur-bloqueur avancent comme d'habitude
    float tick (LfoWave w, float rateHz, float fs, bool ecoute = true)
    {
        float out = 0.0f;
        switch (w)
        {
            case LfoWave::Sine:   if (ecoute) out = std::sin (2.0f * pi * phase); break;
            case LfoWave::Saw:    out = 1.0f - 2.0f * phase; break; // descendante
            case LfoWave::Ramp:   out = 2.0f * phase - 1.0f; break; // montante
            case LfoWave::Square: out = phase < 0.5f ? 1.0f : -1.0f; break;
        }
        phase += rateHz / fs;
        if (phase >= 1.0f)
        {
            phase -= std::floor (phase);
            sh = rng.next(); // échantillonne le bruit à chaque début de cycle
        }
        return out;
    }
};

// Dérive lente de l'accord, quelques centièmes de demi-ton.
struct Drift
{
    Rng rng;
    float value = 0.0f, target = 0.0f;
    int countdown = 0;
    float fsVu = 0.0f, pente = 0.0f;

    explicit Drift (uint32_t seed) { rng.s = seed; }

    float tick (float fs)
    {
        if (--countdown <= 0)
        {
            target = rng.next();
            countdown = (int) (fs * 0.4f);
        }
        if (fs != fsVu) { fsVu = fs; pente = 1.0f / (0.8f * fs); } // même valeur, une division par bloc de fs
        value += (target - value) * pente;
        return value;
    }
};

// Vrai si les n flottants sont tous à +0 (tous les bits à zéro)
inline bool bitsNuls (const float* p, size_t n)
{
    uint32_t acc = 0;
    for (size_t i = 0; i < n; ++i)
    {
        uint32_t b;
        std::memcpy (&b, p + i, 4);
        acc |= b;
    }
    return acc == 0;
}

// Ressort : boucle de réinjection autour d'une chaîne de passe-tout étirés (la dispersion
// qui donne le « boïng »), d'une ligne de retard et d'un passe-bas. Deux ressorts sommés en mono.
//
// Calcul par paquets (chantier d'optimisation, 2026-11-18). Les 80 étages avancent du même pas
// (`stretch` échantillons de retard chacun) : un étage peut donc traiter d'un coup jusqu'à `stretch`
// échantillons, qui ne dépendent pas les uns des autres ; et la boucle ne relit que des échantillons
// écrits il y a toute une ligne de retard. Les deux ressorts sont menés de front, étage par étage.
// Chaque échantillon subit exactement les mêmes opérations, dans le même ordre qu'avant : le résultat
// est identique au bit près, mais les 80 étages ne s'attendent plus l'un l'autre à chaque échantillon.
class Spring
{
public:
    void prepare (double fs, float loopSeconds, float feedback, uint32_t seed)
    {
        fb = feedback;
        stretch = std::max (1, (int) std::lround (fs / (2.0 * 4300.0)));
        stages.assign ((size_t) (numStages * stretch), 0.0f);
        pos = 0;
        delay.assign ((size_t) std::max (8, (int) (fs * loopSeconds)), 0.0f);
        w = 0;
        lpG = std::tan (pi * 4300.0f / (float) fs); lpG = lpG / (1.0f + lpG);
        lp = 0.0f; loopOut = 0.0f;
        rng.s = seed;
    }

    // ce qu'un paquet peut traiter sans repasser par le début d'un tampon
    int room() const { return std::min (stretch - pos, (int) delay.size() - w); }

    // 1. la boucle : y = entrée + réinjection, et la sortie (ce qui sort de la ligne de retard, écrit il y
    //    a delay.size() ≥ m échantillons, passé au passe-bas)
    void loop (const float* x, float* y, float* out, int m)
    {
        for (int k = 0; k < m; ++k)
        {
            y[k] = x[k] + fb * loopOut;
            const float o = delay[(size_t) (w + k)];
            const float v = (o - lp) * lpG;
            const float l = v + lp;
            lp = l + v;
            loopOut = l;
            out[k] = l;
        }
    }

    // 2. l'étage s de la chaîne de passe-tout, sur les m échantillons du paquet
    void stage (int s, float* y, int m)
    {
        float* buf = stages.data() + (size_t) (s * stretch + pos);
        for (int k = 0; k < m; ++k)
        {
            const float wDel = buf[k];
            const float wNow = y[k] - a * wDel;
            y[k] = a * wNow + wDel;
            buf[k] = wNow;
        }
    }

    // 3. l'entrée de la ligne de retard, et le pas suivant
    void write (const float* y, int m)
    {
        for (int k = 0; k < m; ++k) delay[(size_t) (w + k)] = y[k];
        pos += m; if (pos >= stretch) pos = 0;
        w += m;   if (w >= (int) delay.size()) w = 0;
    }

    static constexpr int numStages = 80;

    // tout l'état remis à zéro, sans rien réallouer (appelable sur le fil audio)
    void vider()
    {
        std::fill (stages.begin(), stages.end(), 0.0f);
        std::fill (delay.begin(), delay.end(), 0.0f);
        pos = 0; w = 0; lp = 0.0f; loopOut = 0.0f;
    }

    // tout l'état à +0 : une entrée nulle ne rendrait que des zéros et le laisserait à +0
    bool silent() const
    {
        return bitsNuls (stages.data(), stages.size()) && bitsNuls (delay.data(), delay.size())
            && bitsNuls (&lp, 1) && bitsNuls (&loopOut, 1);
    }

private:
    static constexpr float a = 0.62f;
    std::vector<float> stages; // étage s, case j : stages[s * stretch + j]
    std::vector<float> delay;
    int pos = 0, w = 0, stretch = 1;
    float fb = 0.8f, lpG = 0.0f, lp = 0.0f, loopOut = 0.0f;
    Rng rng;
};

class SpringTank
{
public:
    void prepare (double fs)
    {
        a.prepare (fs, 0.037f, 0.90f, 0x1111u); // ~2,5 s de queue
        b.prepare (fs, 0.043f, 0.89f, 0x2222u);
        hpG = std::tan (pi * 160.0f / (float) fs);
        hpIn.s = 0.0f; hpOut.s = 0.0f;
        asleep = true;
    }

    void process (const float* x, float* out, int n)
    {
        // Au repos (entrée nulle, et tout l'état des deux ressorts et des passe-haut à +0), le calcul ne
        // rendrait que des zéros et laisserait l'état à +0 : le ressort dort. Au réveil, ses tampons
        // circulaires ne contiennent que des zéros, et il reprend comme s'il avait tourné (identique au bit
        // près). Il s'endort une fois la queue éteinte jusqu'au dernier bit.
        bool inputSilent = true;
        for (int i = 0; i < n; ++i) inputSilent = inputSilent && x[i] == 0.0f;
        if (inputSilent && asleep)
        {
            std::fill (out, out + n, 0.0f);
            return;
        }
        constexpr int maxPaquet = 64;
        float in[maxPaquet], ya[maxPaquet], yb[maxPaquet], wa[maxPaquet], wb[maxPaquet];
        for (int i = 0; i < n;)
        {
            const int m = std::min ({ n - i, maxPaquet, a.room(), b.room() });
            for (int k = 0; k < m; ++k) in[k] = hpIn.process (x[i + k], hpG);
            a.loop (in, ya, wa, m);
            b.loop (in, yb, wb, m);
            for (int s = 0; s < Spring::numStages; ++s)
            {
                a.stage (s, ya, m);
                b.stage (s, yb, m);
            }
            a.write (ya, m);
            b.write (yb, m);
            for (int k = 0; k < m; ++k) out[i + k] = hpOut.process (0.5f * (wa[k] + wb[k]), hpG);
            i += m;
        }
        asleep = inputSilent && a.silent() && b.silent() && bitsNuls (&hpIn.s, 1) && bitsNuls (&hpOut.s, 1);
    }

    // Ressort coupé (REVERB à zéro, on ne l'entend plus) : on vide tout, il dort ; au retour du bouton
    // il repart vide, sans rejouer une vieille queue figée
    void vider()
    {
        a.vider(); b.vider();
        hpIn.s = 0.0f; hpOut.s = 0.0f;
        asleep = true;
    }

private:
    Spring a, b;
    OnePoleHP hpIn, hpOut;
    float hpG = 0.0f;
    bool asleep = true;
};

} // namespace gm
