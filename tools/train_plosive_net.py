#!/usr/bin/env python3
"""Train the small plosive-detection MLP and write Source/PlosiveNetWeights.h.

Features come from the SAME C++ extractor the plugin uses (tools/dump_features.cpp), so
training and runtime can never drift apart.

    g++ -O2 -std=c++17 -o dump_features tools/dump_features.cpp
    python3 tools/train_plosive_net.py --dump ./dump_features

The default weights shipped with the project are trained on SYNTHETIC speech-like audio.
For best accuracy on your own voice, add real recordings to --real-dir (see README).
"""
import argparse, os, subprocess, tempfile
import numpy as np
from scipy.signal import lfilter, butter

FS = 48000
RNG = np.random.default_rng(7)


def env_lp(x, ms=4.0):
    a = np.exp(-1.0 / (FS * ms / 1000.0))
    return lfilter([1 - a], [1, -a], x * x)


def lp(x, f, order=2):
    b, a = butter(order, f / (FS / 2)); return lfilter(b, a, x)


def hp(x, f, order=2):
    b, a = butter(order, f / (FS / 2), 'high'); return lfilter(b, a, x)


def vowel(n, f0, nasal=False):
    t = np.arange(n) / FS
    f0t = f0 * (1 + 0.01 * np.sin(2 * np.pi * RNG.uniform(4, 6) * t))
    ph = 2 * np.pi * np.cumsum(f0t) / FS
    F1, F2 = RNG.uniform(300, 900), RNG.uniform(900, 2600)
    y = np.zeros(n)
    top = 900 if nasal else 5000
    for h in range(1, int(top / f0) + 1):
        fh = h * f0
        g = 1.0 / h ** RNG.uniform(0.8, 1.3)
        if not nasal:
            g *= 0.3 + np.exp(-((fh - F1) / 150) ** 2) + 0.7 * np.exp(-((fh - F2) / 250) ** 2)
        y += g * np.sin(h * ph)
    a_n = int(FS * RNG.uniform(0.01, 0.04)); r_n = int(FS * RNG.uniform(0.03, 0.12))
    e = np.ones(n); e[:a_n] = np.linspace(0, 1, a_n); e[-r_n:] = np.linspace(1, 0, r_n)
    return y * e / (np.std(y) + 1e-9)


def plosive_burst(n_total, start, wind_amp):
    """LF wind blast + short broadband click. Returns (signal, lf_component)."""
    dur = int(FS * RNG.uniform(0.02, 0.10)); rise = int(FS * RNG.uniform(0.004, 0.02))
    noise = RNG.standard_normal(dur + 4000)
    lf = hp(lp(noise, RNG.uniform(60, 260), 2), 15, 1)[:dur]
    env = np.exp(-np.arange(dur) / (dur / RNG.uniform(1.5, 3.5)))
    env[:rise] *= np.linspace(0, 1, rise)
    lf = lf * env; lf = lf / (np.max(np.abs(lf)) + 1e-9) * wind_amp
    click = np.zeros(dur)
    cn = int(FS * RNG.uniform(0.002, 0.008))
    click[:cn] = hp(RNG.standard_normal(cn + 200), 800, 2)[:cn] * np.hanning(cn) * wind_amp * RNG.uniform(0.05, 0.5)
    sig = np.zeros(n_total); comp = np.zeros(n_total)
    e = min(n_total, start + dur)
    sig[start:e] = (lf + click)[: e - start]; comp[start:e] = lf[: e - start]
    return sig, comp


def make_clip():
    global FS
    FS = int(RNG.choice([44100, 48000, 48000, 96000]))   # sample-rate augmentation
    n = int(FS * 0.9)
    x = np.zeros(n); lab = np.zeros(n)
    kind = RNG.choice(['plosive', 'plosive', 'plosive', 'vowel', 'vowel', 'vowel', 'nasal', 'fric', 'rumble', 'silence'])
    level = 10 ** (RNG.uniform(-34, -12) / 20)
    # speech content (always possible under a plosive)
    if kind in ('plosive', 'vowel', 'nasal') or RNG.random() < 0.3:
        s = int(FS * RNG.uniform(0.0, 0.3)); d = int(FS * RNG.uniform(0.2, 0.55)); d = min(d, n - s)
        f0 = RNG.uniform(70, 330) if RNG.random() < 0.8 else RNG.uniform(70, 110)  # lots of deep male voices
        x[s:s + d] += level * vowel(d, f0, nasal=(kind == 'nasal'))
    if kind == 'fric':
        s = int(FS * RNG.uniform(0, 0.4)); d = int(FS * RNG.uniform(0.05, 0.25))
        x[s:s + d] += level * 0.7 * hp(RNG.standard_normal(d + 200), 3500)[:d] * np.hanning(d)
    if kind == 'rumble':
        x += level * RNG.uniform(0.5, 3) * lp(RNG.standard_normal(n + 400), RNG.uniform(20, 90))[:n] * 6
    if kind == 'plosive':
        start = int(FS * RNG.uniform(0.15, 0.5))
        amp = level * 10 ** (RNG.uniform(-6, 18) / 20)
        sig, comp = plosive_burst(n, start, amp)
        x += sig
        vow_lf = max(1e-6, np.max(np.sqrt(env_lp(lp(x - sig, 200)))))
        pe = np.sqrt(env_lp(comp))
        lab = ((pe > 0.35 * pe.max()) & (pe > 0.5 * vow_lf)).astype(float)
    x += 10 ** (RNG.uniform(-80, -62) / 20) * RNG.standard_normal(n)
    pk = np.max(np.abs(x)); x = x / pk * min(pk, 0.95)
    return x.astype(np.float32), lab


def features(dump, x, fs=48000):
    with tempfile.TemporaryDirectory() as td:
        fi, fo = os.path.join(td, 'i.f32'), os.path.join(td, 'o.f32')
        x.tofile(fi); subprocess.check_call([dump, fi, fo, str(fs)])
        return np.fromfile(fo, dtype=np.float32).reshape(-1, 8)


def dataset(dump, nclips):
    X, Y = [], []
    for _ in range(nclips):
        x, lab = make_clip(); f = features(dump, x, FS)
        hop = int(round(FS * 0.002))
        y = lab[hop - 1::hop][:len(f)]   # label of the hop's last sample
        X.append(f[:len(y)]); Y.append(y)
    return np.concatenate(X), np.concatenate(Y)


def sig(z): return 1 / (1 + np.exp(-z))


def train(X, Y, H1=16, H2=8, epochs=900, lr=0.01):
    mean, std = X.mean(0), X.std(0) + 1e-6
    Xn = (X - mean) / std
    p = {'W1': RNG.standard_normal((H1, 8)) * 0.5, 'B1': np.zeros(H1),
         'W2': RNG.standard_normal((H2, H1)) * 0.5, 'B2': np.zeros(H2),
         'W3': RNG.standard_normal(H2) * 0.5, 'B3': np.zeros(1)}
    m = {k: np.zeros_like(v) for k, v in p.items()}; v2 = {k: np.zeros_like(v) for k, v in p.items()}
    wpos = 6.0          # modest positive up-weight (rare class)
    sw = np.where(Y > 0.5, wpos, 1.0)
    for ep in range(1, epochs + 1):
        h1 = np.tanh(Xn @ p['W1'].T + p['B1']); h2 = np.tanh(h1 @ p['W2'].T + p['B2'])
        z = h2 @ p['W3'] + p['B3'][0]; out = sig(z)
        dz = (out - Y) * sw / sw.sum()
        g = {'W3': h2.T @ dz, 'B3': np.array([dz.sum()])}
        d2 = np.outer(dz, p['W3']) * (1 - h2 ** 2)
        g['W2'] = d2.T @ h1; g['B2'] = d2.sum(0)
        d1 = (d2 @ p['W2']) * (1 - h1 ** 2)
        g['W1'] = d1.T @ Xn; g['B1'] = d1.sum(0)
        for k in p:
            m[k] = 0.9 * m[k] + 0.1 * g[k]; v2[k] = 0.999 * v2[k] + 0.001 * g[k] ** 2
            p[k] -= lr * (m[k] / (1 - 0.9 ** ep)) / (np.sqrt(v2[k] / (1 - 0.999 ** ep)) + 1e-8)
    return p, mean, std


def predict(p, mean, std, X):
    Xn = (X - mean) / std
    h2 = np.tanh(np.tanh(Xn @ p['W1'].T + p['B1']) @ p['W2'].T + p['B2'])
    return sig(h2 @ p['W3'] + p['B3'][0])


def arr(a): return '{' + ','.join(f'{v:.7g}f' for v in np.ravel(a)) + '}'


def write_header(path, p, mean, std):
    H1, H2 = p['W1'].shape[0], p['W2'].shape[0]
    rows = lambda W: '{' + ','.join(arr(r) for r in W) + '}'
    with open(path, 'w') as f:
        f.write('#pragma once\n// GENERATED by tools/train_plosive_net.py - do not edit by hand\n')
        f.write(f'namespace dpl {{ namespace weights {{\nconstexpr int H1 = {H1}, H2 = {H2};\n')
        f.write(f'constexpr float mean[8] = {arr(mean)};\nconstexpr float stdv[8] = {arr(std)};\n')
        f.write(f'constexpr float W1[H1][8] = {rows(p["W1"])};\nconstexpr float B1[H1] = {arr(p["B1"])};\n')
        f.write(f'constexpr float W2[H2][H1] = {rows(p["W2"])};\nconstexpr float B2[H2] = {arr(p["B2"])};\n')
        f.write(f'constexpr float W3[H2] = {arr(p["W3"])};\nconstexpr float B3 = {p["B3"][0]:.7g}f;\n}}}}\n')


if __name__ == '__main__':
    ap = argparse.ArgumentParser()
    ap.add_argument('--dump', default='./dump_features')
    ap.add_argument('--out', default=os.path.join(os.path.dirname(__file__), '..', 'Source', 'PlosiveNetWeights.h'))
    ap.add_argument('--clips', type=int, default=900)
    a = ap.parse_args()
    X, Y = dataset(a.dump, a.clips); Xv, Yv = dataset(a.dump, 150)
    print('train hops', len(Y), 'positive rate', Y.mean().round(4))
    p, mean, std = train(X, Y)
    pr = predict(p, mean, std, Xv) > 0.5
    tp = ((pr == 1) & (Yv == 1)).sum(); fp = ((pr == 1) & (Yv == 0)).sum(); fn = ((pr == 0) & (Yv == 1)).sum()
    print(f'held-out (synthetic): precision {tp/max(tp+fp,1):.3f}  recall {tp/max(tp+fn,1):.3f}  false-positive rate {fp/(Yv==0).sum():.4f}')
    write_header(a.out, p, mean, std); print('wrote', a.out)
