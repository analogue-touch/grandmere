#pragma once

// Les 35 prises de la face avant, dans l'ordre de la façade (de gauche à droite).

namespace gm
{
enum class JackKind { In, Out, Mult };

enum Jack
{
    GateOut, KbOut, KbVelOut,                              // ARP/SEQ
    ModRateIn, ModWaveOut, ModSyncIn, ShOut,               // MODULATION
    Osc1WaveOut, Osc1PitchIn, Osc1PwmIn,                   // OSCILLATEUR 1
    Osc2WaveOut, Osc2PitchIn, Osc2LinFmIn,                 // OSCILLATEUR 2
    MixOsc1In, MixOsc2In, MixNoiseIn, MixOut,              // MIXER
    Mult1, Mult2, Mult3, Mult4,                            // UTILITIES
    HpfIn, HpfOut, AttIn, AttOut,
    FiltIn, FiltOut, EnvAmtIn, CutoffIn,                   // FILTER
    TrigIn, EnvPosOut, EnvNegOut,                          // ENVELOPE
    VcaAmtIn, VcaIn, ReverbIn,                             // OUTPUT
    NumJacks
};

inline JackKind kindOf (int j)
{
    switch (j)
    {
        case GateOut: case KbOut: case KbVelOut: case ModWaveOut: case ShOut:
        case Osc1WaveOut: case Osc2WaveOut: case MixOut: case HpfOut: case AttOut:
        case FiltOut: case EnvPosOut: case EnvNegOut:
            return JackKind::Out;
        case Mult1: case Mult2: case Mult3: case Mult4:
            return JackKind::Mult;
        default:
            return JackKind::In;
    }
}

// Un câble va d'une source (sortie ou multiple) vers une destination (entrée ou multiple).
// Renvoie false si les deux prises ne peuvent pas être reliées.
inline bool orient (int a, int b, int& src, int& dst)
{
    const auto ka = kindOf (a), kb = kindOf (b);
    if (a == b || ka == kb) return false;
    if (ka == JackKind::Out || (ka == JackKind::Mult && kb == JackKind::In)) { src = a; dst = b; return true; }
    src = b; dst = a;
    return true;
}
} // namespace gm
