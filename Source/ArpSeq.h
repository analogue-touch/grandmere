#pragma once

// Arpégiateur et séquenceur, d'après les pages 29 à 35 du manuel de la machine, étendus pour
// la Reine Mère (pages 44 à 50 du manuel de sa machine et réglages cachés du groupe 2) : accords de 4 notes
// par pas, RATCHET, swing, durée de porte. Les valeurs par défaut des réglages redonnent
// exactement le séquenceur de Grand-mère.
// L'horloge avance en battements ; le processeur la recale sur l'hôte quand il joue.

#include <juce_core/juce_core.h>
#include <array>
#include <cmath>
#include <vector>

namespace gm
{
struct Step
{
    std::array<int, 4> notes { 60, 60, 60, 60 };
    int count = 1;   // notes jouées ensemble (Reine Mère : jusqu'à 4, selon VOICE MODE)
    int ratchet = 1; // frappes dans le pas (RATCHET, jusqu'à 8)
    bool rest = false, tie = false, accent = false;
};

class ArpSeq
{
public:
    enum Mode { Arp, Seq, Rec };
    enum Dir { Order, FwdBack, Random };

    struct Settings
    {
        Mode mode = Arp;
        Dir dir = Order;
        int octSeq = 0;          // ARP : 1 à 3 octaves ; SEQ/REC : séquence 1 à 3
        int slot = -1;           // emplacement de séquence explicite (Reine Mère : 3 banques × 4), sinon octSeq
        bool play = false, hold = false, keysHeld = false;
        bool locked = false;     // l'hôte joue : les pas tombent sur sa grille
        double stepBeats = 0.5;  // durée d'un pas en noires
        // Réglages cachés de la Reine Mère (groupe 2)
        int maxNotes = 1;            // notes par pas à l'enregistrement (VOICE MODE)
        double swing = 0.5;          // place du contretemps, 0,22 à 0,78 (0,5 : droit ; 0,66 : ternaire)
        double gateLength = 0.5;     // part de la frappe où la porte reste ouverte
        bool fwbwRepeat = false;     // aller-retour : rejouer la note du bout (do-mi-sol-sol-mi-do-do…)
        bool randomRepeat = true;    // hasard : le même pas peut revenir deux fois de suite
        bool keyedRestart = true;    // une touche relance la séquence au début (sinon elle reprend)
        bool transposeFromC = false; // transposition par rapport au do central (sinon à la première note)
    };

    // Ce que l'arpégiateur demande à la voix
    struct Target
    {
        virtual ~Target() = default;
        virtual void stepOn (int note, bool legato) = 0;
        virtual void stepOff() = 0;
        // Un pas de plusieurs notes ; une voix monophonique ne joue que la première
        virtual void chordOn (const int* notes, int count, bool legato)
        {
            juce::ignoreUnused (count);
            stepOn (notes[0], legato);
        }
    };

    ArpSeq()
    {
        for (auto& s : seqs) s.reserve (maxSteps);
        arpNotes.reserve (128);
    }

    static constexpr int maxSteps = 256, numSlots = 12, maxRatchet = 8;

    void update (const Settings& next, Target& t)
    {
        if (next.mode == Rec && (set.mode != Rec || next.slot != set.slot) && ! running) recFresh = true;
        const bool wasConsuming = consumes();
        set = next;
        if (running && (! set.play && ! (set.mode == Rec)))
            stop (t);
        else if (running && ! set.hold && ! set.keysHeld)
            stop (t);
        if (wasConsuming && ! consumes() && running) stop (t);
    }

    // Vrai quand les touches pilotent l'arpégiateur/séquenceur au lieu de la voix
    bool consumes() const { return (set.play && set.mode != Rec) || (set.mode == Rec && running); }
    bool recording() const { return set.mode == Rec && ! running; }
    bool sequencing() const { return running && set.mode != Arp; }
    bool isRunning() const { return running; }

    void keyDown (int note, bool othersHeld, Target& t)
    {
        if (set.mode == Arp)
        {
            // nouvelle prise après avoir tout lâché (aussi quand HOLD vient d'être éteint : les notes
            // tenues par HOLD ne restent pas dans l'arpège suivant)
            if (! othersHeld) arpNotes.clear();
            if (std::find (arpNotes.begin(), arpNotes.end(), note) == arpNotes.end()) arpNotes.push_back (note);
            if (! running) start();
            return;
        }
        if (set.mode == Rec && running) // édition en temps réel du pas courant
        {
            const juce::SpinLock::ScopedLockType lock (seqLock);
            if (auto* st = current())
            {
                const int n = juce::jlimit (0, 127, note - transpose); // relu tel quel après sauvegarde
                if (othersHeld && ! st->rest && st->count < chordRoom()) st->notes[(size_t) st->count++] = n;
                else if (! othersHeld) { st->notes[0] = n; st->count = 1; st->rest = false; }
            }
            return;
        }
        {
            const juce::SpinLock::ScopedLockType lock (seqLock); // base() lit la séquence
            transpose = note - (set.transposeFromC ? 60 : base()); // une nouvelle touche transpose la séquence
        }
        if (! running) start();
        juce::ignoreUnused (t);
    }

    void keyUp (int note, bool anyHeld, Target& t)
    {
        if (set.mode == Arp && ! set.hold)
            arpNotes.erase (std::remove (arpNotes.begin(), arpNotes.end(), note), arpNotes.end());
        if (! anyHeld && ! set.hold) stop (t);
    }

    // Enregistrement à l'arrêt (MODE sur REC). Des touches enfoncées ensemble font un accord dans
    // le même pas, jusqu'au nombre de notes de VOICE MODE ; en mono, tenir une note en jouant la
    // suivante les lie.
    void record (int note, bool othersHeld)
    {
        const juce::SpinLock::ScopedLockType lock (seqLock);
        freshen();
        auto& s = seq();
        if (othersHeld && chordOpen && chordRoom() > 1 && ! s.empty() && ! s.back().rest)
        {
            auto& b = s.back();
            if (b.count < chordRoom()) b.notes[(size_t) b.count++] = note;
            return;
        }
        if ((int) s.size() < maxSteps)
        {
            Step st;
            st.notes[0] = note;
            st.tie = (othersHeld && chordRoom() == 1) || pendingTie;
            s.push_back (st);
        }
        pendingTie = false;
        chordOpen = true;
    }

    void tie()
    {
        const juce::SpinLock::ScopedLockType lock (seqLock);
        chordOpen = false;
        if (running) { if (auto* st = current()) st->tie = true; }
        else pendingTie = true;
    }

    void rest()
    {
        const juce::SpinLock::ScopedLockType lock (seqLock);
        chordOpen = false;
        if (running) { if (auto* st = current()) st->rest = true; return; }
        freshen();
        if ((int) seq().size() < maxSteps)
        {
            Step st;
            st.rest = true;
            seq().push_back (st);
        }
    }

    void accent()
    {
        const juce::SpinLock::ScopedLockType lock (seqLock);
        if (running) { if (auto* st = current()) st->accent = true; return; }
        if (! seq().empty()) seq().back().accent = true;
    }

    // RATCHET : chaque appui ajoute une frappe au pas (au pas joué, ou au dernier entré)
    void ratchet()
    {
        const juce::SpinLock::ScopedLockType lock (seqLock);
        Step* st = running ? current() : (seq().empty() ? nullptr : &seq().back());
        if (st != nullptr && ! st->rest) st->ratchet = std::min (st->ratchet + 1, maxRatchet);
    }

    // Voyants REST / TIE / RATCHET (bits 0, 1, 2) : le pas joué, ou en enregistrement le dernier
    // pas entré (et la liaison en attente)
    int stepFlags() const
    {
        const juce::SpinLock::ScopedLockType lock (seqLock);
        const auto& s = seqs[(size_t) slotIndex()];
        const Step* st = nullptr;
        if (running && set.mode != Arp) st = cur >= 0 && cur < (int) s.size() ? &s[(size_t) cur] : nullptr;
        else if (set.mode == Rec && ! s.empty()) st = &s.back();
        int f = (set.mode == Rec && ! running && pendingTie) ? 2 : 0;
        if (st != nullptr)
            f |= (st->rest ? 1 : 0) | (st->tie && running ? 2 : 0) | (st->ratchet > 1 ? 4 : 0);
        return f;
    }

    // Horloge : appelée à chaque échantillon interne
    void tick (double beatInc, float accentDecay, Target& t)
    {
        accentEnv *= accentDecay;
        if (! running) return;
        beat += beatInc;
        double frac;
        const long idx = stepAt (beat / set.stepBeats, frac);
        if (idx != lastIdx)
        {
            lastIdx = idx;
            hit = 0;
            doStep (t);
            return;
        }
        // RATCHET : le pas est découpé en frappes égales, chacune avec sa porte
        const double sub = frac * (double) ratchets;
        const int h = std::min ((int) sub, ratchets - 1);
        if (h != hit && chordCount > 0)
        {
            hit = h;
            if (gateOpen) t.stepOff();
            t.chordOn (chord.data(), chordCount, false);
            gateOpen = true;
            return;
        }
        const bool tiedOut = nextTied && h == ratchets - 1; // la dernière frappe tient jusqu'au pas lié
        if (gateOpen && ! tiedOut && sub - (double) h >= set.gateLength)
        {
            gateOpen = false;
            t.stepOff();
        }
    }

    void syncBeat (double hostBeat) { beat = hostBeat; }
    float accentLevel() const { return accentEnv; }
    int stepCounter() const { return steps; }

    // Sauvegarde des séquences : « 60 62t 64a 48+55+60x3 r … » (+ : accord, x : frappes)
    juce::String toString (int slot) const
    {
        // La séquence est copiée sous le verrou, puis mise en texte hors du verrou : le fil audio (qui prend
        // ce verrou à chaque pas de séquence) n'attend plus pendant qu'on fabrique des chaînes (sauvegarde
        // du set, appelée par l'hôte depuis un autre fil). La copie est réservée avant de prendre le verrou.
        std::vector<Step> copie;
        copie.reserve (maxSteps);
        {
            const juce::SpinLock::ScopedLockType lock (seqLock);
            copie.assign (seqs[(size_t) slot].begin(), seqs[(size_t) slot].end());
        }
        juce::StringArray out;
        for (auto& st : copie)
        {
            if (st.rest) { out.add ("r"); continue; }
            juce::StringArray notes;
            for (int k = 0; k < st.count; ++k) notes.add (juce::String (st.notes[(size_t) k]));
            out.add (notes.joinIntoString ("+") + (st.ratchet > 1 ? "x" + juce::String (st.ratchet) : juce::String())
                     + (st.tie ? "t" : "") + (st.accent ? "a" : ""));
        }
        return out.joinIntoString (" ");
    }

    void fromString (int slot, const juce::String& s)
    {
        std::vector<Step> parsed;
        for (auto& tok : juce::StringArray::fromTokens (s, " ", ""))
        {
            if (tok.isEmpty() || (int) parsed.size() >= maxSteps) continue;
            Step st;
            st.rest = tok == "r";
            if (! st.rest)
            {
                st.count = 0;
                for (auto& n : juce::StringArray::fromTokens (tok.initialSectionContainingOnly ("0123456789+"), "+", ""))
                    if (n.isNotEmpty() && st.count < 4) st.notes[(size_t) st.count++] = juce::jlimit (0, 127, n.getIntValue());
                if (st.count == 0) st.count = 1;
                if (tok.containsChar ('x'))
                    st.ratchet = juce::jlimit (1, maxRatchet, tok.fromFirstOccurrenceOf ("x", false, false).getIntValue());
                st.tie = tok.containsChar ('t');
                st.accent = tok.containsChar ('a');
            }
            parsed.push_back (st);
        }
        const juce::SpinLock::ScopedLockType lock (seqLock);
        seqs[(size_t) slot].assign (parsed.begin(), parsed.end());
    }

private:
    int slotIndex() const { return set.slot >= 0 ? juce::jlimit (0, numSlots - 1, set.slot) : juce::jlimit (0, 2, set.octSeq); }
    std::vector<Step>& seq() { return seqs[(size_t) slotIndex()]; }
    Step* current() { auto& s = seq(); return cur >= 0 && cur < (int) s.size() ? &s[(size_t) cur] : nullptr; }
    int chordRoom() const { return juce::jlimit (1, 4, set.maxNotes); }

    void freshen()
    {
        if (recFresh) { seq().clear(); recFresh = false; } // la première note efface la séquence
    }

    int base()
    {
        for (auto& st : seq()) if (! st.rest) return st.notes[0];
        return 60;
    }

    // Swing : chaque paire de pas garde sa durée, le contretemps arrive plus tôt ou plus tard.
    // Renvoie le numéro du pas et la position dans ce pas (0 à 1).
    long stepAt (double pos, double& frac) const
    {
        const double first = 2.0 * juce::jlimit (0.22, 0.78, set.swing);
        const double pair = std::floor (pos * 0.5);
        const double in = pos - 2.0 * pair;
        if (in < first) { frac = in / first; return 2 * (long) pair; }
        frac = (in - first) / (2.0 - first);
        return 2 * (long) pair + 1;
    }

    void start()
    {
        running = true;
        arpPos = 0;
        if (set.keyedRestart || cur < 0) cur = -1; // sinon la séquence reprend où elle s'était arrêtée
        bounce = 1;
        hit = 0;
        double frac;
        if (set.locked)
        {
            lastIdx = stepAt (beat / set.stepBeats, frac); // départ sur le prochain pas de la grille
        }
        else
        {
            // premier pas tout de suite, en entier, au début d'une paire (pour le swing)
            beat = std::ceil (beat / (2.0 * set.stepBeats)) * 2.0 * set.stepBeats;
            lastIdx = stepAt (beat / set.stepBeats, frac) - 1;
        }
    }

    void stop (Target& t)
    {
        running = false;
        if (gateOpen) t.stepOff();
        gateOpen = false;
        nextTied = false;
        chordCount = 0;
    }

    int advance (int p, int len, int& dir)
    {
        if (len <= 1) return 0;
        switch (set.dir)
        {
            case Order: return (p + 1) % len;
            case FwdBack:
            {
                int n = p + dir;
                if (n >= len || n < 0) { dir = -dir; n = set.fwbwRepeat ? p : p + dir; }
                return juce::jlimit (0, len - 1, n);
            }
            case Random:
            {
                int n = rng.nextInt (len);
                while (! set.randomRepeat && n == p) n = rng.nextInt (len);
                return n;
            }
        }
        return 0;
    }

    void doStep (Target& t)
    {
        ++steps;
        ratchets = 1;
        if (set.mode == Arp)
        {
            chordCount = 0;
            const int n = (int) arpNotes.size();
            const int total = n * (juce::jlimit (0, 2, set.octSeq) + 1);
            if (n == 0) { if (gateOpen) t.stepOff(); gateOpen = false; return; }
            int idx;
            if (set.dir == Order) idx = arpPos % total;
            else if (set.dir == FwdBack)
            {
                // sans répétition : do-mi-sol-mi-do… ; avec : do-mi-sol-sol-mi-do-do…
                const int period = set.fwbwRepeat ? 2 * total : std::max (1, 2 * total - 2);
                const int ph = arpPos % period;
                idx = ph < total ? ph : (set.fwbwRepeat ? period - 1 - ph : period - ph);
            }
            else idx = rng.nextInt (total);
            ++arpPos;
            t.stepOn (arpNotes[(size_t) (idx % n)] + 12 * (idx / n), false);
            gateOpen = true;
            nextTied = false;
            return;
        }

        const juce::SpinLock::ScopedLockType lock (seqLock);
        auto& s = seq();
        const int len = (int) s.size();
        if (len == 0) { if (gateOpen) t.stepOff(); gateOpen = false; chordCount = 0; return; }
        cur = cur < 0 ? 0 : advance (cur, len, bounce);
        const auto& st = s[(size_t) cur];
        if (st.rest)
        {
            if (gateOpen) t.stepOff();
            gateOpen = false;
            chordCount = 0;
        }
        else
        {
            chordCount = st.count;
            for (int k = 0; k < st.count; ++k) chord[(size_t) k] = juce::jlimit (0, 127, st.notes[(size_t) k] + transpose);
            ratchets = st.ratchet;
            t.chordOn (chord.data(), chordCount, st.tie && gateOpen);
            gateOpen = true;
            if (st.accent) accentEnv = 1.0f;
        }
        // Si le pas suivant est lié, la porte reste ouverte jusqu'à lui
        nextTied = false;
        if (set.dir != Random)
        {
            int peekDir = bounce;
            const auto& nx = s[(size_t) advance (cur, len, peekDir)];
            nextTied = ! nx.rest && nx.tie;
        }
    }

    Settings set;
    std::array<std::vector<Step>, numSlots> seqs;
    mutable juce::SpinLock seqLock;
    std::vector<int> arpNotes;
    juce::Random rng;
    std::array<int, 4> chord {};

    bool running = false, gateOpen = false, nextTied = false, recFresh = false, pendingTie = false, chordOpen = false;
    double beat = 0.0;
    long lastIdx = -1;
    int arpPos = 0, cur = -1, bounce = 1, transpose = 0, steps = 0, ratchets = 1, hit = 0, chordCount = 0;
    float accentEnv = 0.0f;
};
} // namespace gm
