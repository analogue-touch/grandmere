# Analyse des enregistrements du banc (.f32 : sortie G, sortie D, entrée ; 48 kHz).
# Usage : python analyse.py <dossier> filtre|oscillation
import sys, os
import numpy as np

RATE = 48000

def load(d, name):
    x = np.fromfile(os.path.join(d, name + ".f32"), dtype=np.float32).reshape(-1, 3).astype(np.float64)
    return x[:, 0], x[:, 2]

def psd(x, n=8192):
    # Welch, fenêtres de Hann à 50 %, on saute la première demi-seconde (mise en route)
    x = x[RATE // 2:]
    w = np.hanning(n)
    segs = [x[i:i + n] * w for i in range(0, len(x) - n, n // 2)]
    return np.mean([np.abs(np.fft.rfft(s)) ** 2 for s in segs], axis=0), np.fft.rfftfreq(n, 1 / RATE)

def response(d, name, ref):
    out, inp = load(d, name)
    p, f = psd(out)
    if np.any(inp != 0):
        q, _ = psd(inp)
    else:
        q, _ = psd(load(d, ref)[0])
    return f, 10 * np.log10(p / q + 1e-30)

def band(f, h, lo, hi):
    m = (f >= lo) & (f <= hi)
    return np.mean(h[m])

def filtre(d, names, ref="ref"):
    print(f"{'rendu':14} {'40 Hz':>7} {'200 Hz':>7} {'pic':>7} {'à':>8} {'4 kHz':>7} {'pente/oct':>9}")
    for n in names:
        f, h = response(d, n, ref)
        m = (f > 30) & (f < 15000)
        i = np.argmax(np.where(m, h, -999))
        b40 = band(f, h, 35, 45)
        s1, s2 = band(f, h, 3800, 4200), band(f, h, 7600, 8400)
        print(f"{n:14} {b40:7.1f} {band(f, h, 190, 210):7.1f} {h[i]:7.1f} {f[i]:7.0f}Hz {s1:7.1f} {s2 - s1:9.1f}")

def oscillation(d, names):
    print(f"{'rendu':10} {'Hz':>9} {'dBFS eff':>9} {'H2':>7} {'H3':>7} {'H5':>7}")
    for n in names:
        out, _ = load(d, n)
        x = out[RATE:]
        nfft = 1 << int(np.log2(len(x)))
        sp = np.abs(np.fft.rfft(x[:nfft] * np.hanning(nfft)))
        f = np.fft.rfftfreq(nfft, 1 / RATE)
        k = np.argmax(sp[5:]) + 5
        # interpolation parabolique du pic
        a, b, c = np.log(sp[k - 1:k + 2] + 1e-30)
        k0 = k + 0.5 * (a - c) / (a - 2 * b + c)
        f0 = k0 * RATE / nfft
        def harm(h):
            j = int(round(k0 * h))
            if j + 3 >= len(sp): return float("nan")
            return 20 * np.log10(sp[j - 3:j + 4].max() / sp[k])
        rms = 20 * np.log10(np.sqrt(np.mean(x ** 2)) + 1e-30)
        print(f"{n:10} {f0:9.1f} {rms:9.1f} {harm(2):7.1f} {harm(3):7.1f} {harm(5):7.1f}")

def derive(d, names, win=0.25):
    # Hauteur fenêtre par fenêtre : écart en cents par rapport à la médiane
    for n in names:
        out, _ = load(d, n)
        x = out[RATE:]
        hop = int(win * RATE)
        nfft = 1 << 16
        freqs = []
        for i in range(0, len(x) - hop, hop):
            s = np.zeros(nfft); s[:hop] = x[i:i + hop] * np.hanning(hop)
            sp = np.abs(np.fft.rfft(s))
            k = np.argmax(sp[5:]) + 5
            a, b, c = np.log(sp[k - 1:k + 2] + 1e-30)
            freqs.append((k + 0.5 * (a - c) / (a - 2 * b + c)) * RATE / nfft)
        f = np.array(freqs)
        cents = 1200 * np.log2(f / np.median(f))
        print(f"{n:12} médiane {np.median(f):8.2f} Hz  écart-type {cents.std():5.1f} ct  min {cents.min():6.1f}  max {cents.max():6.1f}")

if __name__ == "__main__":
    d, mode = sys.argv[1], sys.argv[2]
    names = sys.argv[3:]
    if mode == "filtre": filtre(d, names)
    elif mode == "derive": derive(d, names)
    else: oscillation(d, names)
