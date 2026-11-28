#!/usr/bin/env python3
"""spectrogram.py WAV... -- a picture of each sound, beside it (<name>.png).

A log-frequency spectrogram (50 Hz to 20 kHz, 90 dB of range) over the
sound's waveform envelope, with its peak, RMS and DC printed on it, and one
line per file on stdout: name, seconds, peak, RMS (dBFS), DC, NaN count.
Needs numpy; draws with matplotlib if it is there, else writes the bare
spectrogram as a PNG itself (zlib)."""
import struct
import sys
import wave
import zlib

import numpy as np


def read(path):
    with wave.open(path, 'rb') as w:
        n, rate, ch = w.getnframes(), w.getframerate(), w.getnchannels()
        x = np.frombuffer(w.readframes(n), dtype='<i2').astype(np.float64) / 32768.0
    if ch > 1:
        x = x.reshape(-1, ch).mean(axis=1)
    return x, rate


def stft(x, rate, nfft=2048, hop=256):
    x = np.pad(x, (nfft // 2, nfft // 2))   # (centred: the first strike shows)
    win = np.hanning(nfft)
    frames = 1 + (len(x) - nfft) // hop
    idx = np.arange(nfft)[None, :] + hop * np.arange(frames)[:, None]
    spec = np.abs(np.fft.rfft(x[idx] * win, axis=1)) / (nfft / 4)
    db = 20 * np.log10(np.maximum(spec, 1e-9))
    freqs = np.fft.rfftfreq(nfft, 1 / rate)
    # onto a log axis, 50 Hz .. 20 kHz, 256 rows
    rows = np.geomspace(50, min(20000, rate / 2), 256)
    out = np.empty((frames, len(rows)))
    for k in range(frames):
        out[k] = np.interp(rows, freqs, db[k])
    return out.T[::-1], rows


def png(path, img):
    """img: rows x cols of 0..1, written as a grey-to-amber PNG"""
    h, w = img.shape
    r = (np.clip(img * 1.4, 0, 1) * 255).astype(np.uint8)
    g = (np.clip(img * 1.1 - 0.1, 0, 1) * 200).astype(np.uint8)
    b = (np.clip(img * 0.9 - 0.4, 0, 1) * 120).astype(np.uint8)
    rgb = np.stack([r, g, b], axis=2)
    raw = b''.join(b'\x00' + rgb[y].tobytes() for y in range(h))

    def chunk(t, d):
        c = struct.pack('>I', len(d)) + t + d
        return c + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    data = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0))
    data += chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b'')
    open(path, 'wb').write(data)


def main():
    try:
        import matplotlib
        matplotlib.use('Agg')
        import matplotlib.pyplot as plt
    except ImportError:
        plt = None
    for path in sys.argv[1:]:
        x, rate = read(path)
        nan = int(np.count_nonzero(~np.isfinite(x)))
        peak = float(np.max(np.abs(x))) if len(x) else 0.0
        rms = 20 * np.log10(max(float(np.sqrt(np.mean(x * x))), 1e-12))
        dc = float(np.mean(x))
        name = path.rsplit('/', 1)[-1][:-4]
        print(f'{name:22s} {len(x) / rate:6.2f}s peak {peak:.3f} rms {rms:6.1f} dBFS dc {dc:+.5f} nan {nan}')
        spec, rows = stft(x, rate)
        out = path[:-4] + '.png'
        if plt is None:
            png(out, np.clip((spec + 100) / 90, 0, 1))
            continue
        fig, (a1, a2) = plt.subplots(2, 1, figsize=(9, 4.6), gridspec_kw={'height_ratios': [4, 1]},
                                     sharex=True)
        dur = len(x) / rate
        a1.imshow(spec, aspect='auto', cmap='magma', vmin=-100, vmax=-10,
                  extent=[0, dur, 0, len(rows)])
        ticks = [100, 300, 1000, 3000, 10000]
        a1.set_yticks([np.searchsorted(rows, t) for t in ticks])
        a1.set_yticklabels(['100', '300', '1k', '3k', '10k'])
        a1.set_ylabel('Hz')
        a1.set_title(f'{name}   peak {peak:.3f}   RMS {rms:.1f} dBFS   DC {dc:+.5f}', fontsize=9)
        t = np.arange(len(x)) / rate
        a2.plot(t, x, linewidth=0.3, color='#7a1f1f')
        a2.set_ylim(-1, 1)
        a2.set_xlabel('s')
        fig.tight_layout()
        fig.savefig(out, dpi=90)
        plt.close(fig)


if __name__ == '__main__':
    main()
