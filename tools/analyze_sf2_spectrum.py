#!/usr/bin/env python3
"""Measure largest non-harmonic component in SF2 demo WAVs (48 kHz, 24-bit PCM)."""
import csv
import math
import pathlib
import struct
import sys

import numpy as np


def read_wav(path):
    data = path.read_bytes()
    at = 12
    channels = rate = bits = None
    pcm = None
    while at + 8 <= len(data):
        tag, size = data[at:at + 4], struct.unpack_from('<I', data, at + 4)[0]
        body = at + 8
        if body + size > len(data):
            raise ValueError(f"WAV truncado: {path}")
        if tag == b'fmt ':
            _, channels, rate, _, _, bits = struct.unpack_from('<HHIIHH', data, body)
        if tag == b'data':
            pcm = data[body:body + size]
        at = body + size + (size & 1)
    if not pcm or bits != 24 or channels != 2 or rate != 48000:
        raise ValueError(f"Formato WAV inesperado: {path}")
    raw = np.frombuffer(pcm, dtype=np.uint8).reshape(-1, 6)
    samples = np.empty((len(raw), 2), dtype=np.int32)
    for ch, offset in enumerate((0, 3)):
        x = raw[:, offset].astype(np.int32) | (raw[:, offset + 1].astype(np.int32) << 8) | (raw[:, offset + 2].astype(np.int32) << 16)
        samples[:, ch] = (x ^ 0x800000) - 0x800000
    return samples.astype(np.float64).mean(axis=1) / 8388608.0


def analyze(path, midi):
    x = read_wav(path)
    # 1 s segment after attack; 48k Blackman-Harris window, 0.25 s overlap not needed.
    segment = x[48000:96000]
    if len(segment) != 48000:
        raise ValueError(f"Áudio curto: {path}")
    # Pad to 65536 points, matching the established DSP spectral analysis convention.
    nfft = 65536
    phase = 2 * np.pi * np.arange(len(segment)) / (len(segment) - 1)
    window = 0.35875 - 0.48829 * np.cos(phase) + 0.14128 * np.cos(2 * phase) - 0.01168 * np.cos(3 * phase)
    z = np.fft.rfft(segment * window, nfft)
    amp = np.abs(z) * (2.0 / window.sum())
    freq = np.fft.rfftfreq(nfft, 1 / 48000)
    fundamental = 440.0 * 2 ** ((midi - 69) / 12)
    allowed = (freq > 30) & (freq <= 15000)
    harmonic = np.zeros_like(allowed)
    for h in range(1, int(15000 / fundamental) + 1):
        center = h * fundamental
        harmonic |= np.abs(freq - center) <= max(4 * 48000 / nfft, center * 0.003)
    spur = amp[allowed & ~harmonic]
    max_spur = float(spur.max()) if spur.size else 0
    rms = float(np.sqrt(np.mean(segment ** 2)))
    dc = float(abs(np.mean(segment)))
    return 20 * math.log10(max(max_spur, 1e-12)), 20 * math.log10(max(rms, 1e-12)), 20 * math.log10(max(dc, 1e-12))


def main():
    root = pathlib.Path(sys.argv[1])
    rows = []
    for path in sorted(root.glob('*_midi*.wav')):
        midi = int(path.stem.rsplit('midi', 1)[1])
        spur, rms, dc = analyze(path, midi)
        rows.append((path.name, midi, spur, rms, dc, 'pass' if spur <= -70 else 'source-or-render-above-limit'))
    out = root / 'spectrum.csv'
    with out.open('w', newline='') as f:
        w = csv.writer(f)
        w.writerow(('file', 'midi', 'largest_nonharmonic_dbfs', 'segment_rms_dbfs', 'segment_dc_dbfs', 'status'))
        w.writerows(rows)
    print('file,midi,largest_nonharmonic_dbfs,segment_rms_dbfs,segment_dc_dbfs,status')
    for row in rows:
        print(','.join(map(str, row)))
    print(f'window=48,000 samples 4-term Blackman-Harris, padded FFT=65,536, 48 kHz, band=30 Hz..15 kHz; results={out}')


if __name__ == '__main__':
    main()
