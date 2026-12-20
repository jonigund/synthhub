#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Analisa um arquivo WAV e imprime métricas de áudio em português.
Uso: python3 scripts/analyze_wav.py <arquivo.wav> [--spectrogram saida.png]
"""
import argparse
import math
import struct
import sys
from pathlib import Path

import numpy as np


def parse_wav(path):
    with open(path, "rb") as f:
        data = f.read()

    if data[0:4] != b"RIFF" or data[8:12] != b"WAVE":
        raise ValueError("Arquivo não é um WAV RIFF/WAVE válido.")

    pos = 12
    fmt = None
    audio_data = None
    while pos + 8 <= len(data):
        chunk_id = data[pos : pos + 4]
        chunk_size = struct.unpack("<I", data[pos + 4 : pos + 8])[0]
        pos += 8
        if chunk_id == b"fmt ":
            fmt = data[pos : pos + chunk_size]
        elif chunk_id == b"data":
            audio_data = data[pos : pos + chunk_size]
        pos += chunk_size
        # padding
        if chunk_size % 2 == 1:
            pos += 1

    if fmt is None or audio_data is None:
        raise ValueError("WAV sem partes 'fmt ' ou 'data'.")

    audio_format = struct.unpack("<H", fmt[0:2])[0]  # 1 = PCM
    num_channels = struct.unpack("<H", fmt[2:4])[0]
    sample_rate = struct.unpack("<I", fmt[4:8])[0]
    bits_per_sample = struct.unpack("<H", fmt[14:16])[0]

    if audio_format != 1:
        raise ValueError(f"Formato de áudio não suportado (apenas PCM). Formato: {audio_format}")

    if bits_per_sample == 24:
        # 24-bit signed
        nframes = len(audio_data) // (3 * num_channels)
        samples = np.zeros((nframes, num_channels), dtype=np.float64)
        for i in range(nframes):
            for ch in range(num_channels):
                off = (i * num_channels + ch) * 3
                b = audio_data[off : off + 3]
                val = int.from_bytes(b, "little", signed=True)
                samples[i, ch] = val / 8388607.0
    elif bits_per_sample == 16:
        nframes = len(audio_data) // (2 * num_channels)
        raw = np.frombuffer(audio_data[: nframes * 2 * num_channels], dtype="<i2")
        samples = raw.reshape((nframes, num_channels)).astype(np.float64) / 32767.0
    elif bits_per_sample == 32:
        nframes = len(audio_data) // (4 * num_channels)
        raw = np.frombuffer(audio_data[: nframes * 4 * num_channels], dtype="<i4")
        samples = raw.reshape((nframes, num_channels)).astype(np.float64) / 2147483647.0
    else:
        raise ValueError(f"Bits por amostra não suportado: {bits_per_sample}")

    return sample_rate, samples


def compute_metrics(sample_rate, samples):
    # mono mix
    if samples.ndim == 2:
        mono = np.mean(samples, axis=1)
    else:
        mono = samples.flatten()

    mono = mono.astype(np.float64)
    peak = float(np.max(np.abs(mono))) if len(mono) > 0 else 0.0
    rms = float(np.sqrt(np.mean(mono ** 2))) if len(mono) > 0 else 0.0
    dc = float(np.mean(mono)) if len(mono) > 0 else 0.0

    peak_dbfs = 20.0 * math.log10(peak) if peak > 1e-12 else -120.0
    rms_dbfs = 20.0 * math.log10(rms) if rms > 1e-12 else -120.0

    # Spectral centroid
    n = len(mono)
    if n < 256:
        centroid = 0.0
    else:
        # use a windowed FFT over the whole signal (or mean of frames) - simple: FFT of whole
        window = np.hanning(n)
        spec = np.fft.rfft(mono * window)
        mag = np.abs(spec)
        freqs = np.fft.rfftfreq(n, d=1.0 / sample_rate)
        if np.sum(mag) > 1e-12:
            centroid = float(np.sum(freqs * mag) / np.sum(mag))
        else:
            centroid = 0.0

    # Energy above 20 kHz
    if n >= 256:
        window = np.hanning(n)
        spec = np.fft.rfft(mono * window)
        power = mag ** 2 if 'mag' in dir() else (np.abs(spec) ** 2)
        freqs = np.fft.rfftfreq(n, d=1.0 / sample_rate)
        total_power = float(np.sum(power))
        high_power = float(np.sum(power[freqs > 20000.0]))
        energy_above_20k_pct = (100.0 * high_power / total_power) if total_power > 1e-12 else 0.0
    else:
        energy_above_20k_pct = 0.0

    # T60 estimate (Schroeder): rough
    t60 = estimate_t60(mono, sample_rate)

    return {
        "pico_dbfs": peak_dbfs,
        "rms_dbfs": rms_dbfs,
        "dc": dc,
        "centroide_hz": centroid,
        "t60_s": t60,
        "energia_acima_20khz_pct": energy_above_20k_pct,
    }


def estimate_t60(mono, sample_rate):
    # Schroeder integration (backward integration of squared signal)
    x = mono.astype(np.float64)
    energy = x ** 2
    # backward cumsum
    edc = np.cumsum(energy[::-1])[::-1]
    if len(edc) < 10 or edc[0] < 1e-20:
        return float("nan")
    edc_db = 10.0 * np.log10(edc / (edc[0] + 1e-30) + 1e-30)
    # find region from -5 dB to -35 dB for slope (common)
    times = np.arange(len(edc_db)) / float(sample_rate)
    try:
        i1 = np.where(edc_db <= -5.0)[0]
        i2 = np.where(edc_db <= -35.0)[0]
        if len(i1) == 0 or len(i2) == 0:
            return float("nan")
        start = i1[0]
        end = i2[0]
        if end <= start + 10:
            return float("nan")
        # linear fit: edc_db = a*t + b => slope a (dB/s)
        coef = np.polyfit(times[start:end], edc_db[start:end], 1)
        slope = coef[0]  # dB per second
        if slope >= -1e-6:
            return float("nan")
        t60 = -60.0 / slope
        if t60 < 0 or t60 > 30:
            return float("nan")
        return float(t60)
    except Exception:
        return float("nan")


def save_spectrogram(path_wav, out_png):
    try:
        from PIL import Image
    except Exception as e:
        print(f"Não foi possível importar Pillow: {e}")
        return False

    sr, samples = parse_wav(path_wav)
    if samples.ndim == 2:
        mono = np.mean(samples, axis=1)
    else:
        mono = samples.flatten()

    # compute spectrogram
    nperseg = 1024
    noverlap = 512
    step = nperseg - noverlap
    if len(mono) < nperseg:
        mono = np.pad(mono, (0, nperseg - len(mono)))
    frames = []
    for start in range(0, len(mono) - nperseg + 1, step):
        frame = mono[start : start + nperseg] * np.hanning(nperseg)
        spec = np.fft.rfft(frame)
        mag = np.abs(spec)
        frames.append(20.0 * np.log10(mag + 1e-12))
    if len(frames) == 0:
        print("Áudio muito curto para espectrograma.")
        return False
    S = np.array(frames).T  # (freq bins, time frames)
    # normalize to 0-255
    S_min, S_max = np.percentile(S, 5), np.percentile(S, 99)
    if S_max <= S_min:
        S_max = S_min + 1.0
    S_norm = np.clip((S - S_min) / (S_max - S_min), 0, 1)
    S_img = (S_norm * 255).astype(np.uint8)
    # flip vertically so low freq at bottom
    S_img = np.flipud(S_img)
    img = Image.fromarray(S_img, mode="L")
    img.save(out_png)
    print(f"Espectrograma salvo em: {out_png}")
    return True


def main():
    parser = argparse.ArgumentParser(description="Analisa um arquivo WAV (métricas básicas).")
    parser.add_argument("wav", help="Caminho do arquivo WAV")
    parser.add_argument("--spectrogram", dest="spectrogram", default=None, help="Salvar espectrograma PNG em (opcional)")
    args = parser.parse_args()

    try:
        sr, samples = parse_wav(args.wav)
    except Exception as e:
        print(f"Erro ao ler WAV: {e}")
        sys.exit(1)

    metrics = compute_metrics(sr, samples)
    print("Tabela de métricas (WAV):")
    print("-" * 60)
    print(f"{'Métrica':<30} {'Valor':>20}")
    print("-" * 60)
    print(f"{'Pico (dBFS)':<30} {metrics['pico_dbfs']:>20.2f}")
    print(f"{'RMS (dBFS)':<30} {metrics['rms_dbfs']:>20.2f}")
    print(f"{'DC (média)':<30} {metrics['dc']:>20.6f}")
    print(f"{'Centroide espectral (Hz)':<30} {metrics['centroide_hz']:>20.2f}")
    t60 = metrics["t60_s"]
    t60_str = f"{t60:.3f} s" if not (isinstance(t60, float) and math.isnan(t60)) else "não estimado"
    print(f"{'Tempo de decaimento T60 (estimado)':<30} {t60_str:>20}")
    print(f"{'Energia acima de 20 kHz (%)':<30} {metrics['energia_acima_20khz_pct']:>20.2f}")
    print("-" * 60)

    if args.spectrogram:
        save_spectrogram(args.wav, args.spectrogram)


if __name__ == "__main__":
    main()
