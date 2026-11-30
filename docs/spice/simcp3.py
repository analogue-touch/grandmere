# Simulation du mélangeur à transistors du panneau CP3 (Console Panel Model 3, dessin 993-042644)
# 2N3904 pour les 3392, 2N3906 pour les 4058. MASTER GAIN à fond, sorties à vide (sauf la charge
# du potentiomètre 10 k et du 0,01 µF des prises). Entrée 1 seule pilotée, curseur en haut ; les
# trois autres potentiomètres à zéro (22 k vers la masse).
# Usage : python simcp3.py <ngspice_con.exe> <dossier de sortie>
import sys, os, subprocess
import numpy as np

NG, OUT = sys.argv[1], sys.argv[2]
os.makedirs(OUT, exist_ok=True)

MODELS = """
.model QN NPN(Is=6.734f Xti=3 Eg=1.11 Vaf=74.03 Bf=416.4 Ne=1.259 Ise=6.734f Ikf=66.78m Xtb=1.5 Br=.7371 Nc=2 Rc=1 Cjc=3.638p Mjc=.3085 Vjc=.75 Fc=.5 Cje=4.493p Mje=.2593 Vje=.75 Tr=239.5n Tf=301.2p Itf=.4 Vtf=4 Xtf=2 Rb=10)
.model QP PNP(Is=1.41f Xti=3 Eg=1.11 Vaf=18.7 Bf=180.7 Ne=1.5 Ise=0 Ikf=80m Xtb=1.5 Br=4.977 Nc=2 Isc=0 Ikr=0 Rc=2.5 Cjc=9.728p Mjc=.5776 Vjc=.75 Fc=.5 Cje=8.063p Mje=.3677 Vje=.75 Tr=33.42n Tf=179.3p Itf=.4 Vtf=4 Xtf=6 Rb=10)
"""

def netlist(src1, src2, trim, click=False, analyse="op", sortie="", rload=None):
    cl = "CCL S 0 1u" if click else ""
    ld = f"RLP ra 0 {rload}\nRLM rb 0 {rload}" if rload else ""
    return f"""* CP3
{MODELS}
V12 v12 0 12
VM6 vm6 0 -6
{src1}
{src2}
R2 in1 S 22k
R3 in2 S 22k
R4 0 S 22k
R5 0 S 22k
CS S 0 0.0033u
{cl}
QA CA S E QN
QB CB 0 E QN
RT E vm6 6.8k
RCA v12 CA 15k
RCB v12 CB 15k
QC OM CA EP QP
QD OP CB EP QP
R200 EP nt 200
RTR nt v12 {trim}
R560a OM vm6 560
R560b OP vm6 560
RF OP S 47k
R100a OP ra 100
R6A ra 0 10k
C13 ra 0 0.01u
R100b OM rb 100
R6B rb 0 10k
C11 rb 0 0.01u
{ld}
.options reltol=1e-5 method=gear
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

def op(trim, nodes=("ra", "rb", "S", "CA", "CB", "EP", "E", "OP", "OM")):
    data = os.path.join(OUT, "op.dat").replace("\\", "/")
    run("op", netlist("V1 in1 0 DC 0", "V2 in2 0 DC 0", trim, analyse="op",
                      sortie=f"wrdata {data} " + " ".join(f"v({n})" for n in nodes)))
    x = np.loadtxt(data).ravel()
    return dict(zip(nodes, x[1::2]))

def harm(y, ncyc, m):
    n = len(y)
    sp = np.abs(np.fft.rfft(y)) / n * 2
    return sp[m * ncyc]

def tran(trim, a1, f1=100.0, a2=0.0, f2=1000.0, ncyc=10, click=False, rload=None):
    data = os.path.join(OUT, "tr.dat").replace("\\", "/")
    step = 1.0 / f1 / 400
    tstop = (ncyc + 3) / f1
    run("tr", netlist(f"V1 in1 0 SIN(0 {a1} {f1})", f"V2 in2 0 SIN(0 {a2} {f2})", trim, click,
                      f"tran {step:.3g} {tstop:.4g} 0 {step / 4:.3g}\nlinearize v(ra) v(rb) v(S)",
                      f"wrdata {data} v(ra) v(rb) v(S)", rload))
    x = np.loadtxt(data)
    n = int(round(ncyc / f1 / step))
    return x[-n:, 1], x[-n:, 3], x[-n:, 5]

def rapport(y, ncyc):
    f = harm(y, ncyc, 1)
    db = lambda m: 20 * np.log10(harm(y, ncyc, m) / f + 1e-12)
    return y.max(), y.min(), f, db(2), db(3), db(4), db(5), y.mean()

if __name__ == "__main__":
    # 1. MINUS OFFSET TRIM : sortie - à 0 V
    lo, hi = 0.0, 100.0
    for _ in range(40):
        t = 0.5 * (lo + hi)
        v = op(t)["rb"]
        if v > 0: lo = t
        else: hi = t
    trim = 0.5 * (lo + hi)
    o = op(trim)
    print(f"MINUS OFFSET TRIM : {trim:.1f} ohm (plage 0-100 lue)")
    for k, v in o.items():
        print(f"  {k:3s} {v:8.3f} V")
    ia = (12 - o["CA"]) / 15e3
    itail_p = (12 - o["EP"]) / (200 + trim)
    print(f"  queue NPN {(o['E'] + 6) / 6.8e3 * 1000:.3f} mA ; queue PNP {itail_p * 1000:.2f} mA")

    # 2. Gain petit signal et distorsion selon le niveau, entrée 1 à 100 Hz
    print("\nSinus 100 Hz sur l'entrée 1 (curseur en haut), MASTER à fond :")
    print(f"{'crête':>7} | {'sortie + : crête+':>17} {'crête-':>7} {'gain':>6} {'H2':>6} {'H3':>6} {'H4':>6} {'H5':>6} {'moy.':>6} |"
          f" {'sortie - : crête+':>17} {'crête-':>7} {'H2':>6} {'H3':>6} | {'noeud S':>8}")
    for a in [0.1, 0.5, 1.0, 2.0, 2.5, 3.0, 4.0, 6.0, 10.0]:
        p, m, s = tran(trim, a)
        rp = rapport(p, 10)
        rm = rapport(m, 10)
        print(f"{a:5.2f} V | {rp[0]:15.2f} V {rp[1]:7.2f} {20 * np.log10(rp[2] / a):6.2f} {rp[3]:6.1f} {rp[4]:6.1f} {rp[5]:6.1f} {rp[6]:6.1f} {rp[7]:6.2f} |"
              f" {rm[0]:15.2f} V {rm[1]:7.2f} {rm[3]:6.1f} {rm[4]:6.1f} | {s.max() - s.min():6.3f} V cc")

    # 3. Une voie forte écrase-t-elle une voie faible ? entrée 2 : 1 kHz à 0,2 V crête
    print("\nVoie faible (entrée 2, 1 kHz, 0,2 V crête) en présence d'une voie forte (entrée 1, 100 Hz) :")
    ref = None
    for a in [0.0, 1.0, 2.0, 3.0, 4.0, 6.0, 10.0]:
        p, m, s = tran(trim, a, 100.0, 0.2, 1000.0)
        k = harm(p, 10, 10)
        ref = ref or k
        print(f"  entrée 1 à {a:5.2f} V crête : 1 kHz en sortie + {20 * np.log10(k / ref):6.1f} dB")

    # 4. Filtre anti-clic (SW5) : réponse
    print("\nFiltre anti-clic (SW5, 1 µF au noeud de sommation), sinus 0,5 V :")
    for f in [20, 100, 300, 1000, 3000]:
        nc = max(4, int(f / 50))
        p, m, s = tran(trim, 0.5, float(f), ncyc=nc, click=True)
        p0, m0, s0 = tran(trim, 0.5, float(f), ncyc=nc, click=False)
        print(f"  {f:5d} Hz : {20 * np.log10(harm(p, nc, 1) / harm(p0, nc, 1)):6.2f} dB")

    # 5. Charge en sortie (entrée d'un module à 10 k)
    print("\nSortie + chargée par 10 k :")
    for a in [2.0, 3.0, 6.0]:
        p, m, s = tran(trim, a, rload=10e3)
        rp = rapport(p, 10)
        print(f"  {a:4.1f} V : crête+ {rp[0]:6.2f} V, crête- {rp[1]:6.2f} V, H2 {rp[3]:6.1f}, H3 {rp[4]:6.1f}")

    # 6. Butée haute selon la résistance de queue PNP (200 ohm + ajustable 0-100 ohm)
    print("\nButées de la sortie + selon la queue PNP (entrée 6 V crête) :")
    for t in [0.7, 50.0, 100.0]:
        o = op(t)
        p, mm, s = tran(t, 6.0)
        r = rapport(p, 10)
        print(f"  queue {200 + t:5.0f} ohm : sortie - au repos {o['rb']:6.2f} V ; butées {r[0]:5.2f} / {r[1]:5.2f} V (rapport {r[0] / -r[1]:4.2f}), H2 {r[3]:6.1f}, H3 {r[4]:6.1f}")

    # 7. Forme du coude (balayage continu)
    print("\nCoude de la sortie + (balayage continu de l'entrée 1) :")
    for t in [0.7, 50.0]:
        data = os.path.join(OUT, "dc.dat").replace("\\", "/")
        run("dc", netlist("V1 in1 0 DC 0", "V2 in2 0 DC 0", t, analyse="dc V1 -4 4 0.01", sortie=f"wrdata {data} v(ra) v(S)"))
        x = np.loadtxt(data)
        vin, vo, vs = x[:, 0], x[:, 1], x[:, 3]
        sel = np.abs(vin) < 0.5
        g = np.polyfit(vin[sel], vo[sel], 1)
        lin = np.polyval(g, vin)
        print(f"  queue {200 + t:.0f} ohm : gain {g[0]:.3f}, butées {vo.max():.2f} / {vo.min():.2f} V")
        for side in ["+", "-"]:
            lim = vo.max() if side == "+" else vo.min()
            msk = vo > g[1] if side == "+" else vo < g[1]
            for frac in [0.8, 0.9, 0.95, 0.98]:
                tgt = g[1] + frac * (lim - g[1])
                i = np.argmin(np.abs(np.where(msk, vo, 1e9) - tgt))
                print(f"    côté {side}, {frac * 100:3.0f} % de la butée : écart à la droite {20 * np.log10(abs((vo[i] - g[1]) / (lin[i] - g[1]))):6.2f} dB")
