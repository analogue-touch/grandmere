# Simulation SPICE de l'oscillateur du Voyager (carte analogique 11-404P, VCO 1, feuille 9),
# avec ngspice. Relevé dans ../releve-vco.md.
#
# Au composant près : cœur (C63 3,9 nF au polystyrène contre +5 V, suiveur U53-A, comparateur
# U53-B en monostable C57/R313/RN11-C, interrupteurs 4066 U54-A/C/D, compensation de l'aigu
# C56/RP11/R312) et mise en forme complète (U55-A à D, Q40/Q41 et C59, OTA 13700 U65-A dosé
# par Q48, comparateur à hystérésis U55-D, couplages C71/C58), jusqu'à la sortie #151 chargée
# par l'entrée du mixeur (R408 10 kΩ + R410 100 Ω, feuille 2).
# Décrits par leur effet : le convertisseur exponentiel (MAT04) devient une source de courant
# idéale (la forme ne dépend que de ce courant) ; les TL07x deviennent des amplis à un pôle
# (3 MHz, 13 V/µs, sorties à 1,5 V des rails) ; les 4066 des interrupteurs de 150 Ω commutant
# à 7,5 V ; l'OTA 13700 suit Iabc · tanh(Vd / 2Vt).
# Tension de forme W (#224 → U60-A → U41-D) : de −5 à +5 V (MUXCV, feuille 1 de la carte CPU).
#
# Usage : python simvco.py <ngspice_con.exe> <dossier de sortie>

import sys, os, subprocess
import numpy as np

NGSPICE, OUT = sys.argv[1], sys.argv[2]
os.makedirs(OUT, exist_ok=True)

C63 = 3.9e-9

MODELS = """
.model Q3904 NPN(Is=6.734f Xti=3 Eg=1.11 Vaf=74.03 Bf=416.4 Ne=1.259 Ise=6.734f Ikf=66.78m Xtb=1.5 Br=.7371 Nc=2 Isc=0 Ikr=0 Rc=1 Cjc=3.638p Mjc=.3085 Vjc=.75 Fc=.5 Cje=4.493p Mje=.2593 Vje=.75 Tr=239.5n Tf=301.2p Itf=.4 Vtf=4 Xtf=2 Rb=10)
.model Q3906 PNP(Is=1.41f Xti=3 Eg=1.11 Vaf=18.7 Bf=180.7 Ne=1.5 Ise=0 Ikf=80m Xtb=1.5 Br=4.977 Nc=2 Isc=0 Ikr=0 Rc=2.5 Cjc=9.728p Mjc=.5776 Vjc=.75 Fc=.5 Cje=8.063p Mje=.3677 Vje=.75 Tr=33.42n Tf=179.3p Itf=.4 Vtf=4 Xtf=6 Rb=10)
.model D4148 D(Is=2.52n Rs=.568 N=1.752 Cjo=4p M=.4 tt=20n)
.model S4066 SW(Vt=7.5 Vh=0.5 Ron=150 Roff=1e10)
.subckt TL07X inp inn out vcc vee
G1 0 n1 cur='max(-13m, min(13m, 0.01885*(v(inp)-v(inn))))'
C1 n1 0 1n
R1 n1 0 10.6meg
* le noeud interne ne doit pas s'emballer en saturation (sinon le comparateur répond en retard)
Bh hi 0 V='v(vcc)-1.4'
Bl lo 0 V='v(vee)+1.4'
Dh n1 hi DCL
Dl lo n1 DCL
.model DCL D(Is=1e-12 N=0.05)
B2 o2 0 V='max(v(vee)+1.5, min(v(vcc)-1.5, v(n1)))'
Ro o2 out 50
.ends
"""

def netlist(w, iexp, tstop, step, data, sortie="v(out151) v(a) v(e41) v(o55d) v(t)"):
    return f"""* VCO 1 du Voyager
{MODELS}
Vp15 p15 0 15
Vm15 m15 0 -15
Vp10 p10 0 10
Vm10 m10 0 -10
Vp5 p5 0 5
Vw w 0 {w}
* --- coeur ---
Iexp x m15 DC {iexp}
C63 x p5 {C63}
S54a x p5 bus 0 S4066
XU53a x a a p15 m15 TL07X
XU53b n a o p15 m15 TL07X
C57 o n 100p
R313 o n 4.7meg
RN11c n t 10k
C56 t 0 1u
* RP11 10 k au milieu : 5 k vers t, 5 k vers la masse depuis le curseur
RP11a wip t 5k
RP11b wip 0 5k
R312 wip s54d 4.7k
S54d s54d p15 bus 0 S4066
D36 o k D4148
RN11b k 0 10k
S54c p15 bus k 0 S4066
RN11d bus 0 10k
D37 o k37 D4148
RN11a k37 0 10k
* --- mise en forme ---
* U55-B : W en non inverseur, R314 15 k, R318 18 k vers -10, R319 24 k vers -15
XU55b w n55b vb p15 m15 TL07X
R314 vb n55b 15k
R318 n55b m10 18k
R319 n55b m15 24k
* U55-A : rampe sur +, R324 120 k + RP13 (50 k) vers +5, R315 49,9 k depuis U55-B, R326 23,7 k
XU55a a n55a va p15 m15 TL07X
R324 p5 n55a 170k
R315 vb n55a 49.9k
R326 va n55a 23.7k
* repli : Q40 (émetteur commun, 10 k / 10 k), Q41 suiveur, C59 10 nF // R345 10 k vers -10
Q40 c40 va e40 Q3904
R347 e40 m10 10k
R346 p10 c40 10k
Q41 p10 c40 e41 Q3904
R345 e41 m10 10k
C59 e41 m10 10n
R348 e41 c71 100k
C71 c71 ota_n 220n
R350 ota_n 0 1k
R351 ota_p 0 1k
* U55-C et Q48 : courant de commande de l'OTA
XU55c 0 n55c vc p15 m15 TL07X
RN10a w n55c 100k
R316 vc n55c 120k
R317 n55c m15 560k
RN13a vc e48 22k
Q48 c48 0 e48 Q3906
RN13b c48 abc 22k
Vabc abc m138 0
Vm138 m138 0 -13.8
* OTA 13700 U65-A : sortie en courant vers #151
Bota 0 out151 I='max(i(Vabc),0)*tanh((v(ota_p)-v(ota_n))/0.0517)'
* U55-D : comparateur à hystérésis, seuil tiré de W
XU55d p55d n55d o55d p15 m15 TL07X
R320 a p55d 3.3k
R322 o55d p55d 1meg
R293 w n55d 33k
RN10b p5 n55d 100k
R325 n55d 0 330k
R323 o55d c58 82k
C58 c58 out151 220n
* charge : entrée du mixeur (R408 10 k puis R410 100 ohms)
Rmix out151 0 10.1k
.ic v(t)=0.2 v(x)=5
.options reltol=1e-4 abstol=1e-11 method=gear maxord=2
.control
tran {step} {tstop} 0 {step} uic
linearize {sortie}
wrdata {data} {sortie}
.endc
.end
"""

def run(name, text):
    path = os.path.join(OUT, name + ".cir")
    with open(path, "w", encoding="ascii", errors="ignore") as f:
        f.write(text)
    r = subprocess.run([NGSPICE, "-b", path], capture_output=True, text=True)
    if r.returncode != 0 or "rror" in r.stdout:
        err = [l for l in (r.stdout + r.stderr).splitlines() if "rror" in l]
        print(name, "ÉCHEC :", err[:5])
    return r

def simule(name, w, iexp, tstop, step):
    data = os.path.join(OUT, name + ".dat").replace("\\", "/")
    run(name, netlist(w, iexp, tstop, step, data))
    x = np.loadtxt(data)
    # wrdata : t, v1, t, v2, ... -> on garde t et les valeurs
    return x[:, 0], x[:, 1::2]

if __name__ == "__main__":
    import json
    # Réglage rapide : fréquence obtenue pour un courant donné, forme scie
    t, v = simule("essai", -1.7, 20e-6, 0.02, "1u")
    out = v[:, 0]
    m = t > 0.01
    tt, yy = t[m], out[m] - out[m].mean()
    z = np.where((yy[:-1] < 0) & (yy[1:] >= 0))[0]
    print("passages par zéro :", len(z), "fréquence ≈", (len(z) - 1) / (tt[z[-1]] - tt[z[0]]) if len(z) > 2 else 0)
    print("rampe a : min", v[m, 1].min(), "max", v[m, 1].max(), " seuil t :", v[m, 4].mean())
    print("sortie : min", out[m].min(), "max", out[m].max())
