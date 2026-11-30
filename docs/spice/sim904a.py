# Simulation SPICE du 904A (schéma R. A. Moog dwg 1149) avec ngspice.
#
# Au transistor près : paire d'attaque Q7/Q8 (R45 47 Ω entre émetteurs), quatre barreaux Q9-Q16,
# chaîne de polarisation 680/220/220/220/68 Ω depuis +12 V, condensateurs de gamme 0,075 µF.
# Décrits par leur effet : la source de courant Q6 (courant imposé = coupure), le tampon d'entrée
# Q22/Q23 (gain GIN, estimé d'après R11/R10 et R16/R14/R19), le tampon de sortie Q17-Q21 (gain
# GOUT, choisi pour que l'auto-oscillation arrive vers 80 % de la régénération) avec son vrai
# couplage C4/C9 10 µF sur R39/R35 680 Ω, et la régénération R22 en fondu entrée / contre-réaction.
# Transistors : modèle 2N3904 (pas de modèle SPICE publié du 2N3392 d'origine).
#
# Usage : python sim904a.py <ngspice_con.exe> <dossier de sortie>

import sys, os, subprocess
import numpy as np

NGSPICE, OUT = sys.argv[1], sys.argv[2]
os.makedirs(OUT, exist_ok=True)

GIN = 0.071      # V différentiels aux bases d'attaque par V d'entrée (estimé)
GOUT = 70.0      # V de sortie par V différentiel sur le 4e condensateur (choisi : k max = 5)
CAP = 0.075e-6
VT = 0.02585

MODEL = (".model QN NPN(Is=6.734f Xti=3 Eg=1.11 Vaf=74.03 Bf=416.4 Ne=1.259 Ise=6.734f Ikf=66.78m "
         "Xtb=1.5 Br=.7371 Nc=2 Rc=1 Cjc=3.638p Mjc=.3085 Vjc=.75 Fc=.5 Cje=4.493p Mje=.2593 "
         "Vje=.75 Tr=239.5n Tf=301.2p Itf=.4 Vtf=4 Xtf=2 Rb=10)")

def courant(fc):
    # fc = I / (8 pi C VT)  (Stinchcombe) ; I = courant total de la paire d'attaque
    return fc * 8 * np.pi * CAP * VT

def netlist(source, a, fc, analyse, sortie, ecarts=None):
    e = ecarts or {}
    caps = [CAP * (1 + e.get(f"c{i}", 0.0)) for i in range(4)]
    return f"""* 904A
{MODEL}
.model QNb NPN(Is={6.734e-15 * (1 + e.get('is', 0.0))} Xti=3 Eg=1.11 Vaf=74.03 Bf=416.4 Ne=1.259 Ise=6.734f Ikf=66.78m Xtb=1.5 Br=.7371 Nc=2 Rc=1 Cjc=3.638p Mjc=.3085 Vjc=.75 Fc=.5 Cje=4.493p Mje=.2593 Vje=.75 Tr=239.5n Tf=301.2p Itf=.4 Vtf=4 Xtf=2 Rb=10)
VCC vcc 0 12
R29 vcc vb4 68
R28 vb4 vb3 220
R27 vb3 vb2 220
R26 vb2 vb1 220
R25b vb1 0 680
{source}
* régénération : fondu entre l'entrée et la contre-réaction
Bw w 0 V={1 - a}*v(in)+{a}*v(fb)
* tampon d'entrée : tension différentielle aux bases d'attaque autour de +3,72 V
Bp bp 0 V=3.72+{GIN / 2}*v(w)
Bn bn 0 V=3.72-{GIN / 2}*v(w)
Q8 ta0 bp e8 QN
Q7 tb0 bn e7 QNb
R45a e8 et 23.5
R45b e7 et 23.5
Itail et 0 DC {courant(fc)}
Q10 ta1 vb1 ta0 QN
Q9  tb1 vb1 tb0 QN
Q12 ta2 vb2 ta1 QN
Q11 tb2 vb2 tb1 QN
Q14 ta3 vb3 ta2 QN
Q13 tb3 vb3 tb2 QN
Q16 vcc vb4 ta3 QN
Q15 vcc vb4 tb3 QN
C1 ta0 tb0 {caps[0]}
C2 ta1 tb1 {caps[1]}
C3 ta2 tb2 {caps[2]}
C4 ta3 tb3 {caps[3]}
* tampon de sortie : différence sur le 4e condensateur, couplage 10 µF / 680 Ω, gain
Bd d 0 V=v(ta3)-v(tb3)
Cc d hp 10u
Rc hp 0 680
Bo out 0 V={GOUT}*v(hp)
Rfb out fb 1
Cfb fb 0 1p
.options reltol=1e-4 method=gear
.control
{analyse}
{sortie}
.endc
.end
"""

def run(name, text):
    path = os.path.join(OUT, name + ".cir")
    with open(path, "w", encoding="ascii", errors="ignore") as f: # ngspice : pas d'accents
        f.write(text)
    r = subprocess.run([NGSPICE, "-b", path], capture_output=True, text=True)
    if r.returncode != 0 or "error" in r.stdout.lower():
        err = [l for l in r.stdout.splitlines() if "rror" in l]
        print(name, "ÉCHEC :", err[:3])

def tran(name, src, a, fc, t, step, ecarts=None):
    data = os.path.join(OUT, name + ".dat").replace("\\", "/")
    run(name, netlist(src, a, fc, f"tran {step} {t} 0 {step}\nlinearize v(out)",
                      f"wrdata {data} v(out)", ecarts))
    x = np.loadtxt(data)
    return x[:, 0], x[:, 1]

def ac(name, a, fc):
    data = os.path.join(OUT, name + ".dat").replace("\\", "/")
    run(name, netlist("Vin in 0 DC 0 AC 1", a, fc, "ac dec 60 5 50k",
                      f"wrdata {data} vdb(out)"))
    x = np.loadtxt(data)
    return x[:, 0], x[:, 1]

def spectre(t, y, skip):
    dt = t[1] - t[0]
    y = y[t >= skip]
    n = len(y)
    sp = np.abs(np.fft.rfft((y - y.mean()) * np.hanning(n)))
    f = np.fft.rfftfreq(n, dt)
    k = np.argmax(sp[3:]) + 3
    a0, b0, c0 = np.log(sp[k - 1:k + 2] + 1e-30)
    k0 = k + 0.5 * (a0 - c0) / (a0 - 2 * b0 + c0)
    def h(m):
        j = int(round(k0 * m))
        return 20 * np.log10(sp[j - 3:j + 4].max() / sp[k]) if j + 3 < len(sp) else float("nan")
    rms = np.sqrt(np.mean(y ** 2))
    return k0 * (f[1] - f[0]), rms, h(2), h(3), h(5)

if __name__ == "__main__":
    print(f"courant pour 1 kHz : {courant(1000) * 1e6:.1f} µA")

    # 1. Petit signal : perte de grave, avec et sans le fondu d'entrée
    print("\n1. Réponse petit signal (coupure nominale 1 kHz), dB de la sortie")
    print(f"{'régén.':>7} {'k':>5} {'40 Hz':>7} {'pic':>7} {'à':>8} {'sans fondu':>11}")
    for a in [0.0, 0.2, 0.4, 0.6, 0.7, 0.76]:
        f, db = ac(f"ac{int(a * 100):02d}", a, 1000)
        g40 = np.interp(40, f, db)
        m = (f > 100) & (f < 5000)
        i = np.argmax(np.where(m, db, -999))
        sans = g40 - 20 * np.log10(max(1 - a, 1e-9))
        print(f"{a:7.2f} {a * GIN * GOUT:5.2f} {g40:7.1f} {db[i]:7.1f} {f[i]:7.0f}Hz {sans:11.1f}")

    # 2. Saturation : sinus 100 Hz, sans régénération, coupure haute
    print("\n2. Saturation, sinus 100 Hz, régénération 0, coupure 10 kHz")
    print(f"{'entrée':>8} {'ecarts':>7} {'sortie':>8} {'H2':>7} {'H3':>7} {'H5':>7}")
    ecarts_reels = {"is": 0.05, "c0": 0.02, "c1": -0.015, "c2": 0.01, "c3": -0.02}
    for amp in [0.25, 1.0, 2.0, 4.0, 8.0]:
        for nom, ec in [("aucun", None), ("réels", ecarts_reels)]:
            t, y = tran(f"sat{amp:g}-{nom[0]}", f"Vin in 0 SIN(0 {amp} 100)", 0.0, 10000, 0.12, "4u", ec)
            f0, rms, h2, h3, h5 = spectre(t, y, 0.02)
            print(f"{amp:6.2f} V {nom:>7} {20 * np.log10(rms):6.1f}dBV {h2:7.1f} {h3:7.1f} {h5:7.1f}")

    # 3. Le pic de résonance glisse-t-il avec le niveau ? (k ≈ 2,3)
    print("\n3. Pic de résonance selon le niveau (k = 2,3, coupure nominale 1 kHz)")
    a = 2.3 / (GIN * GOUT)
    freqs = np.arange(500, 1400, 50)
    for amp in [0.05, 1.0, 3.0]:
        gains = []
        for fr in freqs:
            t, y = tran("pic", f"Vin in 0 SIN(0 {amp} {fr})", a, 1000, 0.06, "4u")
            yy = y[t > 0.03]
            gains.append(np.sqrt(np.mean(yy ** 2)) / (amp / np.sqrt(2)))
        g = np.array(gains)
        i = np.argmax(g)
        print(f"  entrée {amp:4.2f} V : pic à {freqs[i]} Hz, {20 * np.log10(g[i]):5.1f} dB")

    # 4. Auto-oscillation : amorcée par une impulsion, régénération 90 % (k = 4,5)
    print("\n4. Auto-oscillation (k = 4,5)")
    print(f"{'coupure':>8} {'ecarts':>7} {'mesuré':>9} {'niveau':>9} {'H2':>7} {'H3':>7} {'H5':>7}")
    for fc, dur in [(40, 2.0), (80, 1.5), (200, 0.8), (1000, 0.4), (5000, 0.2)]:
        for nom, ec in [("aucun", None), ("réels", ecarts_reels)]:
            step = f"{min(4e-6, 1 / fc / 200):.2g}"
            t, y = tran(f"osc{fc}-{nom[0]}", "Vin in 0 PULSE(0 0.5 0 1u 1u 50u 10)", 0.9, fc, dur, step, ec)
            f0, rms, h2, h3, h5 = spectre(t, y, dur / 2)
            print(f"{fc:6d}Hz {nom:>7} {f0:8.1f}Hz {20 * np.log10(rms + 1e-12):6.1f}dBV {h2:7.1f} {h3:7.1f} {h5:7.1f}")
