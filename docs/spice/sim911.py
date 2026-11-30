# Simulation de l'enveloppe Moog 911 (schéma 993-041815, rév. 1220) avec ngspice.
# 2N3904 pour les 2N3392, 2N3906 pour les 2N4058, 1N4148 pour CL-1, JFET générique pour le 2N4303.
# Câblage de la bascule : variante B (déclenchement -> Q14 par R25, impulsion du comparateur -> Q11
# par R18) ; variante A (tout relié, comme le dessin le laisse croire si le croisement est une jonction).
# Usage : python sim911.py <ngspice_con.exe> <dossier de sortie>
import sys, os, subprocess
import numpy as np

NG, OUT = sys.argv[1], sys.argv[2]
os.makedirs(OUT, exist_ok=True)

MODELS = """
.model QN NPN(Is=6.734f Xti=3 Eg=1.11 Vaf=74.03 Bf=416.4 Ne=1.259 Ise=6.734f Ikf=66.78m Xtb=1.5 Br=.7371 Nc=2 Rc=1 Cjc=3.638p Mjc=.3085 Vjc=.75 Fc=.5 Cje=4.493p Mje=.2593 Vje=.75 Tr=239.5n Tf=301.2p Itf=.4 Vtf=4 Xtf=2 Rb=10)
.model QP PNP(Is=1.41f Xti=3 Eg=1.11 Vaf=18.7 Bf=180.7 Ne=1.5 Ise=0 Ikf=80m Xtb=1.5 Br=4.977 Nc=2 Isc=0 Ikr=0 Rc=2.5 Cjc=9.728p Mjc=.5776 Vjc=.75 Fc=.5 Cje=8.063p Mje=.3677 Vje=.75 Tr=33.42n Tf=179.3p Itf=.4 Vtf=4 Xtf=6 Rb=10)
.model DS D(Is=2.52n Rs=.568 N=1.752 Cjo=4p M=.4 tt=20n)
.model JN NJF(Vto=-3 Beta=0.67m Lambda=0.01 Is=1e-14 Cgs=5p Cgd=5p)
.model SWG SW(Ron=1 Roff=1G Vt=0.5 Vh=0.1)
"""

def netlist(variant, vsus, vz, ra, rd, rr, g_on, g_off, analyse, sortie):
    joint = "Rjoint xt xc 1m" if variant == "A" else ""
    return f"""* 911
{MODELS}
V12 v12 0 12
VM6 vm6 0 -6
* déclenchement en S : la porte ferme un contact vers la masse
R2 v12 T 1k
VG g 0 PULSE(0 1 {g_on} 1u 1u {g_off - g_on} 1)
S1 T 0 g 0 SWG
R4 T b3 10k
R5 b3 0 1k
Q3 c3 b3 0 QN
R1 T xt 3.3k
R40 xt 0 3.3k
R25 xt b14 3.3k
{joint}
* attaque : Q4 coupe Q1 quand la bascule change d'état
R3 T P 4.7k
Q4 P J v12 QP
R7 P b1 4.7k
R6 v12 b1 1k
Q1 c1 b1 v12 QP
R9 c1 r9 100
R10 r9 C {ra}
C1 C vm6 10u
* relâchement
R8 c3 r8 100
R12 r8 C {rr}
* déclin vers le maintien
R11 C r11 {rd}
R13 r11 c2 100
Q2 c2 b2 S QN
R24 B b2 3.3k
R26 v12 S 12k
Q8 vm6 bw S QP
VSUS bw 0 DC {vsus}
* tampon de sortie
RG C gj 10k
J5 d5 gj s5 JN
R41 v12 d5 330
Q6 s5 b6 e6 QN
VZ b6 0 DC {vz}
R15 e6 vm6 750
Q7 c7 s5 OUT QN
R16 v12 c7 100
R17 OUT vm6 10k
* comparateur
R33 OUT b9 33k
R34 b9 vm6 33k
Q9 cq9 b9 ee QN
R35 v12 cq9 22k
Q10 cq10 cq9 ee QN
R37 v12 cq10 22k
R36 ee vm6 3.3k
DCL 0 ee DS
C3 cq10 n38 0.01u
R38 n38 xc 3.3k
R39 xc 0 3.3k
R18 xc b11 3.3k
* bascule (deux portes NON-OU)
R19 v12 J 470
CJ J 0 220p
R20 J A 4.7k
Q11 A b11 0 QN
Q12 A b12 0 QN
R21 A b13 47k
Q13 B b13 0 QN
Q14 B b14 0 QN
R23 v12 B 4.7k
R22 B b12 47k
.options reltol=1e-4 method=gear itl4=100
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

def comparateur():
    # le comparateur seul, sortie forcée par une source, balayage montant puis descendant
    txt = f"""* comparateur 911
{MODELS}
V12 v12 0 12
VM6 vm6 0 -6
VO OUT 0 DC 0
R33 OUT b9 33k
R34 b9 vm6 33k
Q9 cq9 b9 ee QN
R35 v12 cq9 22k
Q10 cq10 cq9 ee QN
R37 v12 cq10 22k
R36 ee vm6 3.3k
DCL 0 ee DS
.control
dc VO 0 10 0.002
wrdata {os.path.join(OUT, 'cmpu.dat').replace(chr(92), '/')} v(cq10) v(ee)
dc VO 10 0 -0.002
wrdata {os.path.join(OUT, 'cmpd.dat').replace(chr(92), '/')} v(cq10) v(ee)
.endc
.end
"""
    run("cmp", txt)
    for nm in ["cmpu", "cmpd"]:
        x = np.loadtxt(os.path.join(OUT, nm + ".dat"))
        vo, vc, ve = x[:, 0], x[:, 1], x[:, 3]
        i = np.argmin(np.abs(vc - 6.0))
        print(f"  balayage {'montant ' if nm == 'cmpu' else 'descendant'} : Q10 collecteur passe 6 V à sortie = {vo[i]:.3f} V ; "
              f"noeud des émetteurs {ve[0]:.3f} V -> {ve[-1]:.3f} V")

def zero_trim():
    lo, hi = -6.0, 0.0
    for _ in range(40):
        vz = 0.5 * (lo + hi)
        data = os.path.join(OUT, "z.dat").replace("\\", "/")
        run("z", netlist("B", 2.0, vz, 1e3, 1e3, 1e3, 1.0, 2.0, "op", f"wrdata {data} v(OUT) v(C)"))
        x = np.loadtxt(data).ravel()
        if x[1] > 0: lo = vz  # plus de courant dans Q6 -> Vgs plus grand -> sortie plus haute
        else: hi = vz
    return vz, x[1], x[3]

def enveloppe(variant, vsus, vz, ra=1e3, rd=1e3, rr=1e3, g_on=2e-3, g_off=90e-3, tstop=160e-3):
    data = os.path.join(OUT, f"env{variant}.dat").replace("\\", "/")
    run(f"env{variant}", netlist(variant, vsus, vz, ra, rd, rr, g_on, g_off,
                                f"tran 10u {tstop} 0 10u\nlinearize v(OUT) v(C) v(A) v(B)",
                                f"wrdata {data} v(OUT) v(C) v(A) v(B)"))
    x = np.loadtxt(data)
    return x[:, 0], x[:, 1], x[:, 3], x[:, 5], x[:, 7]

if __name__ == "__main__":
    print("1. Comparateur seul (Q9/Q10, CL-1)")
    comparateur()

    vz, vo, vc = zero_trim()
    print(f"\n2. Réglage ZERO TRIM : base de Q6 à {vz:.3f} V -> sortie au repos {vo * 1000:.2f} mV (condensateur à {vc * 1000:.1f} mV)")

    tau = 1100 * 10e-6
    print(f"\n3. Enveloppe complète, attaque/déclin/relâchement à 1 k + 100 ohm (tau = {tau * 1000:.0f} ms)")
    for variant in ["B", "A"]:
        for vsus in [2.3, 5.3]:
            t, out, c, a, b = enveloppe(variant, vsus, vz)
            g_on, g_off = 2e-3, 90e-3
            m = (t > g_on) & (t < g_off)
            ip = np.argmax(np.where(m, out, -99))
            tp = t[ip] - g_on
            # cible de l'attaque : ajustement de V = Vinf - (Vinf - V0) e^{-t/tau} sur la montée
            ta = t[(t > g_on) & (t < g_on + tp)] - g_on
            ya = out[(t > g_on) & (t < g_on + tp)]
            v0 = out[np.searchsorted(t, g_on) - 1]
            best = None
            for vinf in np.linspace(max(ya.max(), 0.1) + 0.05, 30, 2000):
                z = np.log(np.clip((vinf - ya) / (vinf - v0), 1e-9, None))
                k = np.polyfit(ta, z, 1)
                err = np.sum((z - np.polyval(k, ta)) ** 2)
                if best is None or err < best[0]: best = (err, vinf, -1 / k[0])
            sus = out[np.searchsorted(t, g_off) - 2]
            end = out[-1]
            print(f"  variante {variant}, maintien {vsus:.1f} V : départ {v0:6.3f} V, crête {out[ip]:6.3f} V à {tp * 1000:6.2f} ms "
                  f"({tp / tau:4.2f} tau) ; cible ajustée {best[1]:6.2f} V, tau ajusté {best[2] * 1000:5.2f} ms ; "
                  f"rapport cible/crête {(best[1] - v0) / (out[ip] - v0):4.2f} ; fin de porte {sus:6.3f} V ; fin {end * 1000:6.1f} mV")
            np.savetxt(os.path.join(OUT, f"env{variant}_{vsus}.txt"), np.c_[t, out, a, b][::5], fmt="%.6g")
