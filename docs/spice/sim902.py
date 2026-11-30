# Simulation du coeur du VCA Moog 902 (schéma 993-041813, rév. 1068) avec ngspice.
# Transistors : 2N3904 pour les 2N3392, 2N3906 pour les 2N4058 (pas de modèle publié des originaux).
# CL-1 : diode au silicium 1N4148 (type exact non donné sur le schéma).
# Usage : python sim902.py <ngspice_con.exe> <dossier de sortie>
import sys, os, subprocess
import numpy as np

NG, OUT = sys.argv[1], sys.argv[2]
os.makedirs(OUT, exist_ok=True)

MODELS = """
.model QN NPN(Is=6.734f Xti=3 Eg=1.11 Vaf=74.03 Bf=416.4 Ne=1.259 Ise=6.734f Ikf=66.78m Xtb=1.5 Br=.7371 Nc=2 Rc=1 Cjc=3.638p Mjc=.3085 Vjc=.75 Fc=.5 Cje=4.493p Mje=.2593 Vje=.75 Tr=239.5n Tf=301.2p Itf=.4 Vtf=4 Xtf=2 Rb=10)
.model QNm NPN(Is={ISM} Xti=3 Eg=1.11 Vaf=74.03 Bf=416.4 Ne=1.259 Ise=6.734f Ikf=66.78m Xtb=1.5 Br=.7371 Nc=2 Rc=1 Cjc=3.638p Mjc=.3085 Vjc=.75 Fc=.5 Cje=4.493p Mje=.2593 Vje=.75 Tr=239.5n Tf=301.2p Itf=.4 Vtf=4 Xtf=2 Rb=10)
.model QP PNP(Is=1.41f Xti=3 Eg=1.11 Vaf=18.7 Bf=180.7 Ne=1.5 Ise=0 Ikf=80m Xtb=1.5 Br=4.977 Nc=2 Isc=0 Ikr=0 Rc=2.5 Cjc=9.728p Mjc=.5776 Vjc=.75 Fc=.5 Cje=8.063p Mje=.3677 Vje=.75 Tr=33.42n Tf=179.3p Itf=.4 Vtf=4 Xtf=6 Rb=10)
.model DS D(Is=2.52n Rs=.568 N=1.752 Cjo=4p M=.4 tt=20n)
"""

def netlist(src, mode, vtp, kp2, kp4=0.5, ism=6.734e-15, analyse="op", sortie=""):
    # mode 'lin' : R16 2,2 k entre TP-L et l'émetteur de Q10 ; 'exp' : liaison directe
    emit = "R16 tp e10 2.2k" if mode == "lin" else "R16 tp e10 1m"
    p4 = 2500 * kp4 + 1e-3
    return f"""* 902
{MODELS.replace('{ISM}', repr(ism))}
V12 v12 0 12
VM6 vm6 0 -6
R9 v12 v12f 10
C3 v12f 0 80u
R40 vm6 vm6f 33
C4 vm6f 0 400u
* entrée : borne + (upper) sur Q7, borne lower à la masse
{src}
R33 in b7 8.2k
R34 b7 0 1k
R28 0 b6 8.2k
R29 b6 0 1k
Q6 c6 b6 e6 QN
Q7 c7 b7 e7 QN
R30 e6 e7 1k
R31 e6 vm6 10k
R32 e7 vm6 10k
R18 c6 p1a 100
R19 c7 p1b 100
RP1a p1a nb 12.5
RP1b p1b nb 12.5
R7 nb 0 330
C2 nb 0 10u
R8 nb na 330
R10 v12f na 470
* paire commandée Q8/Q9
R20 na c8 150
R21 na c9 150
Q8 c8 c6 e8 QNm
Q9 c9 c7 e9 QN
Rup e8 e9 100
RPba e8 wt 50
RPbb e9 wt 50
R35 wt c10 470
* source de courant exponentielle Q10, base sur CL-1
R36 vp12 n36 750
VP12 vp12 0 12
RP4 n36 b10 {p4}
D1 b10 0 DS
Q10 c10 b10 e10 QN
VTP tp 0 DC {vtp}
{emit}
* étage de sortie : paire PNP Q11/Q12, source Q13
Q11 lo c8 e11 QP
Q12 up c9 e12 QP
R25 e11 p3a 15
R26 e12 p3b 15
RP3a p3a w3 1.25
RP3b p3b w3 1.25
Q13 w3 b13 e13 QP
R11 v12f e13 120
R12 v12f p2t 820
RP2a p2t b13 {250 * (1 - kp2) + 1e-3}
RP2b b13 p2b {250 * kp2 + 1e-3}
R22 p2b 0 2.7k
R37 lo vm6f 680
R38 up vm6f 680
.options reltol=1e-5 abstol=1e-13 method=gear
.control
{analyse}
{sortie}
.endc
.end
"""

def run(name, text):
    path = os.path.join(OUT, name + ".cir")
    with open(path, "w", encoding="ascii", errors="ignore") as f:
        f.write(text)
    r = subprocess.run([NG, "-b", path], capture_output=True, text=True)
    if "rror" in r.stdout or r.returncode != 0:
        print(name, "ECHEC", [l for l in (r.stdout + r.stderr).splitlines() if "rror" in l][:4])
    return r.stdout

def op(mode, vtp, kp2, kp4=0.5, ism=6.734e-15, nodes=("lo", "up", "na", "nb", "c8", "c9", "e11", "w3", "vm6f", "e8", "c10")):
    data = os.path.join(OUT, "op.dat").replace("\\", "/")
    vs = " ".join(f"v({n})" for n in nodes) + " i(VTP)"
    run("op", netlist("Vin in 0 DC 0", mode, vtp, kp2, kp4, ism, "op", f"wrdata {data} {vs}"))
    x = np.loadtxt(data).ravel()
    vals = x[1::2]
    d = dict(zip(list(nodes) + ["iTP"], vals))
    d["iR37"] = (d["lo"] - d["vm6f"]) / 680
    d["iR38"] = (d["up"] - d["vm6f"]) / 680
    return d

def gain_ac(mode, vtp, kp2, kp4=0.5):
    data = os.path.join(OUT, "ac.dat").replace("\\", "/")
    run("ac", netlist("Vin in 0 DC 0 AC 1", mode, vtp, kp2, kp4, analyse="ac lin 1 1k 1k",
                      sortie=f"wrdata {data} vdb(lo)"))
    x = np.loadtxt(data).ravel()
    return x[1]

def tran(mode, vtp, kp2, amp, kp4=0.5, ism=6.734e-15, f0=1000.0, ncyc=10):
    data = os.path.join(OUT, "tr.dat").replace("\\", "/")
    step = 1.0 / f0 / 200
    tstop = (ncyc + 3) / f0
    run("tr", netlist(f"Vin in 0 SIN(0 {amp} {f0})", mode, vtp, kp2, kp4, ism,
                      f"tran {step:.3g} {tstop:.4g} 0 {step / 4:.3g}\nlinearize v(lo)", f"wrdata {data} v(lo)"))
    x = np.loadtxt(data)
    t, y = x[:, 0], x[:, 1]
    n = int(round(ncyc / f0 / step))
    y = y[-n:]
    sp = np.abs(np.fft.rfft(y)) / n * 2
    k = ncyc
    h = lambda m: 20 * np.log10(sp[m * k] / sp[k] + 1e-12)
    return y.max(), y.min(), 20 * np.log10(sp[k] / np.sqrt(2) / 0.775), h(2), h(3), h(5), y.mean()

if __name__ == "__main__":
    # 1. Polarisation de sortie : P2 réglé pour 0 V en sortie, à fond en LIN (TP-L = -4,8 V, lu)
    lo, hi = 0.0, 1.0
    for _ in range(40):
        k = 0.5 * (lo + hi)
        v = op("lin", -4.8, k)["lo"]
        if v > 0: hi = k  # plus de courant -> sortie plus haute ; ajuster selon le signe
        else: lo = k
    kp2 = 0.5 * (lo + hi)
    o = op("lin", -4.8, kp2)
    if abs(o["lo"]) > 0.05:  # mauvais sens : on inverse la recherche
        lo, hi = 0.0, 1.0
        for _ in range(40):
            k = 0.5 * (lo + hi)
            v = op("lin", -4.8, k)["lo"]
            if v < 0: hi = k
            else: lo = k
        kp2 = 0.5 * (lo + hi)
        o = op("lin", -4.8, kp2)
    print(f"P2 (OUT BIAS) : curseur {kp2:.3f}")
    print("Point de repos, LIN à fond (TP-L = -4,8 V) :")
    for kk, vv in o.items():
        print(f"  {kk:5s} {vv * (1000 if kk.startswith('i') else 1):9.3f} {'mA' if kk.startswith('i') else 'V'}")
    itail_lin = abs(o["iTP"])

    # 2. Gain petit signal à 1 kHz, sortie + (lower) / entrée + (upper)
    g_lin_max = gain_ac("lin", -4.8, kp2)
    print(f"\nGain à fond, LIN : {g_lin_max:.2f} dB (procédure d'essai : +5 à +7 dB)")
    # P4 réglé pour que EXP à fond (TP-L = 0) donne le même niveau que LIN (étape 12, lu)
    lo, hi = 0.0, 1.0
    for _ in range(30):
        k = 0.5 * (lo + hi)
        g = gain_ac("exp", 0.0, kp2, k)
        if g > g_lin_max: lo = k  # plus de résistance -> moins de courant dans CL-1 -> base plus basse
        else: hi = k
    kp4 = 0.5 * (lo + hi)
    print(f"P4 (INP BIAS) réglé à {kp4:.3f} : EXP à fond = {gain_ac('exp', 0.0, kp2, kp4):.2f} dB")

    print("\nLoi du gain (dB relatifs au plein gain) :")
    print(" EXP : TP-L (mV)  gain   pente théorique 0,039 V/V de commande")
    for v in [0, 20, 40, 60, 80, 100, 120, 160, 200, 240]:
        g = gain_ac("exp", v / 1000, kp2, kp4) - g_lin_max
        cv = v / 1000 / 0.039
        print(f"   {v:4d} mV (= {cv:4.2f} V de commande en moins)  {g:7.2f} dB  ({g / max(cv, 1e-9):6.2f} dB/V)")
    print(" LIN : TP-L (V)  gain   (courant de queue)")
    for v in [-4.8, -4.2, -3.6, -3.0, -2.4, -1.8, -1.2, -0.6, -0.3, 0.0, 0.2, 0.4, 0.6, 1.2]:
        g = gain_ac("lin", v, kp2, kp4) - g_lin_max
        it = abs(op("lin", v, kp2, kp4)["iTP"])
        print(f"   {v:5.2f} V  {g:7.2f} dB  I = {it * 1000:6.3f} mA   (gain proportionnel au courant : {20 * np.log10(max(it, 1e-12) / itail_lin):7.2f} dB)")

    # 3. Distorsion et écrêtage à plein gain (LIN à fond)
    print("\nPlein gain (LIN, TP-L -4,8 V), sinus 1 kHz sur l'entrée + :")
    print(f"{'crête entrée':>12} {'sortie +crête':>13} {'-crête':>8} {'niveau':>9} {'H2':>7} {'H3':>7} {'H5':>7}")
    for a in [0.1, 0.5, 1.096, 2.0, 3.0, 4.0, 6.0, 10.0]:
        mx, mn, lvl, h2, h3, h5, m = tran("lin", -4.8, kp2, a, kp4)
        print(f"{a:10.3f} V {mx:11.2f} V {mn:7.2f} V {lvl:6.1f}dBu {h2:7.1f} {h3:7.1f} {h5:7.1f}")

    # 4. Distorsion selon le gain, entrée 0 dBu
    print("\nEntrée 0 dBu (1,096 V crête), selon la commande EXP :")
    print(f"{'TP-L':>7} {'gain':>8} {'H2':>7} {'H3':>7} {'H5':>7}")
    for v in [0, 30, 60, 90, 120]:
        mx, mn, lvl, h2, h3, h5, m = tran("exp", v / 1000, kp2, 1.096, kp4)
        print(f"{v:5d}mV {lvl:6.1f}dBu {h2:7.1f} {h3:7.1f} {h5:7.1f}")

    # 5. Déséquilibre : Is de Q8 +10 %
    print("\nDéséquilibre Q8/Q9 (Is +10 %), entrée 0 dBu :")
    for v in [0, 60, 120]:
        mx, mn, lvl, h2, h3, h5, m = tran("exp", v / 1000, kp2, 1.096, kp4, ism=6.734e-15 * 1.10)
        mx0, mn0, lvl0, *_ , m0 = tran("exp", v / 1000, kp2, 0.0, kp4, ism=6.734e-15 * 1.10)
        print(f"  TP-L {v:3d} mV : niveau {lvl:6.1f} dBu, H2 {h2:6.1f}, H3 {h3:6.1f} ; continu de sortie sans signal {m0 * 1000:7.1f} mV")
