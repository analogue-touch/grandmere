# Tables d'ondes de l'oscillateur du Voyager (carte 11-404P), tirées du SPICE (simvco.py), pour Grand-mère.
#
# Entrée : le fichier tables.npy écrit par la simulation (forme, fréquence, fréquence mesurée,
# une période moyenne sur 4096 points, prise à partir de la remise à zéro du condensateur).
# Sortie : Source/TablesVco.h.
#
# Une table par octave (27,5 Hz à 7 040 Hz) pour le triangle et la scie. Chaque table sert de
# f_i à f_(i+1) et ne garde que les harmoniques sous 20 kHz à f_(i+1) : pas de repliement, quelle
# que soit la fréquence d'échantillonnage à partir de 44,1 kHz. Le niveau est commun à toutes les
# formes (le rapport entre elles est celui du circuit) ; l'échelle est posée pour que la scie
# garde l'amplitude crête à crête qu'elle avait dans le plugin (2,0), donc le même calage du
# mélangeur. Signe : inversé, comme l'inverse le mixeur du Voyager (entrée − de l'OTA U76).
#
# Usage : python tablesvco.py <tables.npy> <TablesVco.h>

import sys
import numpy as np

src, dst = sys.argv[1], sys.argv[2]
rows = np.load(src, allow_pickle=True)
N = 2048
FREQS = [27.5 * 2 ** i for i in range(9)]

per = {}
for nom, f, fm, p in rows:
    per[(nom, float(f))] = np.asarray(p, dtype=float)

# échelle commune : scie à 110 Hz -> 2,0 crête à crête
saw110 = per[("saw", 110.0)]
echelle = -2.0 / (saw110.max() - saw110.min())

def limite(p, kmax):
    s = np.fft.rfft(p - p.mean())
    s[kmax + 1:] = 0
    s[0] = 0
    # ré-échantillonnage à N points par la FFT
    full = np.zeros(N // 2 + 1, complex)
    k = min(len(s), N // 2 + 1)
    full[:k] = s[:k] * (N / len(p))
    return np.fft.irfft(full, N)

out = ["// Généré par docs/spice/tablesvco.py depuis la simulation SPICE de l'oscillateur d'origine (relevé : docs/releve-vco.md)",
       "// (docs/spice/simvco.py). Ne pas modifier à la main.",
       "#pragma once", "", "namespace gm::vco", "{",
       f"constexpr int tableSize = {N};", f"constexpr int nbTables = {len(FREQS)};",
       "constexpr float freqBase = 27.5f; // table i : de 27,5 · 2^i à 27,5 · 2^(i+1) Hz", ""]
niveaux = {}
for nom in ("tri", "saw"):
    out.append(f"inline constexpr float {nom}[nbTables][tableSize] = {{")
    for i, f in enumerate(FREQS):
        kmax = max(1, int(20000.0 / (2 * f)))
        t = echelle * limite(per[(nom, f)], kmax)
        out.append("    { " + ", ".join(f"{v:.6e}f" for v in t) + " },")
    out.append("};")
    out.append("")
# formes impulsionnelles : niveau et rapport cyclique mesurés à 110 Hz
for nom in ("sq", "nar"):
    p = per[(nom, 110.0)]
    q = echelle * (p - p.mean())
    haut = q > 0.5 * (q.max() + q.min())
    cyc = 1.0 - haut.mean()  # part basse, au début de la période (après inversion)
    assert not haut[40:60].any(), 'la période doit commencer à l’état bas'
    # hauteur du front montant (au milieu de la période), sans le penché de C58
    e = int(np.argmax(np.abs(np.diff(q[100:-100])))) + 100
    saut = abs(q[e + 40] - q[e - 40])
    niveaux[nom] = (saut, cyc)
out.append(f"constexpr float carreCrete = {niveaux['sq'][0]:.4f}f;   // hauteur du front, même échelle")
out.append(f"constexpr float carreBas = {niveaux['sq'][1]:.4f}f;   // part de la période à l'état bas, au début")
out.append(f"constexpr float etroitCrete = {niveaux['nar'][0]:.4f}f;")
out.append(f"constexpr float etroitBas = {niveaux['nar'][1]:.4f}f;")
out.append("// couplage C58 (220 nF) vers la charge du mixeur : passe-haut d'environ 7,8 Hz sur l'impulsion")
out.append("constexpr float couplageHz = 7.8f;")
out.append("}")
open(dst, "w", encoding="utf-8").write("\n".join(out) + "\n")
print("échelle", echelle, "impulsions", niveaux)
for nom in ("tri", "saw"):
    for f in (110.0, 1760.0):
        p = echelle * per[(nom, f)]
        print(nom, f, "crête à crête", round(p.max() - p.min(), 3))
