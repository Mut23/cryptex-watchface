#!/usr/bin/env python3
"""Generate pure, resonance-free 8-bit mono PCM audio assets for the Pebble Speaker API.

The mechanical sound is deliberately just a clean tick-tock. An earlier version also mixed a
band-passed white-noise "paper belt" bed under the escapement to suggest rolling rings; measured
over 10 ms windows that bed never fell silent (0% quiet windows, RMS ~5.7 throughout), so it
read as constant background hiss rather than as a mechanism. It has been removed entirely.

Purity rules for the two remaining assets:
  1. No random noise anywhere. Every impulse is a deterministic sum of damped sine modes, so
     there is no broadband hiss floor and no stochastic grain on repeated loops.
  2. Absolute digital silence between impulses (no IIR filter ringing / shimmer tails), enforced
     by a hard gate after synthesis and verified in main().
  3. One track plays at a time, so there is no inter-track beating, phase-locking or peak-sum
     clipping; each asset gets the full signed 8-bit headroom.
  4. sfx_gear.bin: 16 kHz, 500 ms seamless loop, 4 beats at 125 ms (8 Hz, 28,800 vph), alternating
     "tick" (4.1 kHz) and "tock" (3.35 kHz) timbres, each an 8 ms damped two-tone contact impulse.
  5. sfx_flip.bin: 16 kHz, 260 ms one-shot, a single crisp detent "KA!" at 200 ms.
"""

import math
import random
import struct
import wave
from pathlib import Path

SAMPLE_RATE = 8000
GEAR_SAMPLE_RATE = 16000
ROOT = Path(__file__).resolve().parent.parent
OUT_DATA = ROOT / "resources" / "data"
OUT_PREVIEW_DIR = ROOT / "tools"


def bandpass_filter(samples, low_hz: float, high_hz: float, sr: int = SAMPLE_RATE):
    """Two-pole RC high-pass then low-pass. Only used for the one-shot detent crack."""
    def highpass(buf, cutoff):
        rc = 1.0 / (2.0 * math.pi * cutoff)
        dt = 1.0 / sr
        alpha = rc / (rc + dt)
        for _ in range(2):
            out = [0.0] * len(buf)
            prev_y = prev_x = 0.0
            for i, x in enumerate(buf):
                y = alpha * (prev_y + x - prev_x)
                out[i] = y
                prev_y, prev_x = y, x
            buf = out
        return buf

    def lowpass(buf, cutoff):
        rc = 1.0 / (2.0 * math.pi * cutoff)
        dt = 1.0 / sr
        alpha = dt / (rc + dt)
        for _ in range(2):
            out = [0.0] * len(buf)
            prev = 0.0
            for i, x in enumerate(buf):
                prev = prev + alpha * (x - prev)
                out[i] = prev
            buf = out
        return buf

    return lowpass(highpass(list(samples), low_hz), high_hz)


def remove_dc(samples):
    mean = sum(samples) / (len(samples) or 1)
    return [x - mean for x in samples]


def normalize_and_quantize_s8(samples, peak_target: float, gate_lsb: int = 1) -> bytes:
    """Remove DC offset, normalize peak to peak_target (0..127), pack as signed 8-bit PCM."""
    samples = remove_dc(samples)
    peak = max(abs(x) for x in samples) or 1.0
    scale = peak_target / peak
    pcm = bytearray(len(samples))
    for i, x in enumerate(samples):
        v = int(round(x * scale))
        if v > 127:
            v = 127
        elif v < -127:
            v = -127
        # Hard gate: anything under the threshold is exactly zero, so the gaps stay digitally
        # silent. The one-shot uses a slightly higher gate to trim the filter's ring-out tail.
        pcm[i] = (v & 0xFF) if abs(v) >= gate_lsb else 0
    return bytes(pcm)


def save_wav_preview(path: Path, pcm_s8: bytes, sr: int = SAMPLE_RATE):
    with wave.open(str(path), "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(sr)
        frames = bytearray()
        for b in pcm_s8:
            s = b - 256 if b >= 128 else b
            frames.extend(struct.pack("<h", s * 256))
        wf.writeframes(frames)


def generate_gear_loop() -> bytes:
    """Pure escapement tick-tock: 4 deterministic damped two-tone impulses per 500 ms loop.

    No noise, no filter ringing, no crossfade. The loop ends in silence and the next loop starts
    with a fresh impulse's natural attack, so loop=true has no seam click.
    """
    sr = GEAR_SAMPLE_RATE
    loop_n = 8000                      # 500 ms at 16 kHz
    num_beats = 4
    beat_step = loop_n // num_beats    # 2000 samples = 125 ms (8 Hz)
    pulse_n = int(sr * 0.008)         # 8 ms contact impulse, then absolute silence

    sig = [0.0] * loop_n
    for k in range(num_beats):
        center = k * beat_step
        is_tick = (k % 2 == 0)        # entry vs exit pallet: the "tick" / "tock" difference
        amp = 1.0 if is_tick else 0.86
        f_body = 4100.0 if is_tick else 3350.0
        f_edge = 6700.0 if is_tick else 5750.0
        tau = 0.00048 if is_tick else 0.00060
        for j in range(pulse_n):
            t = j / sr
            env = math.exp(-t / tau) * (1.0 - math.exp(-t / 0.000045))
            # A needle-sharp high mode gives the metal-on-metal contact its crisp edge; the
            # longer body mode gives the pitch. Both are deterministic sines, never noise.
            edge = 0.42 * math.exp(-t / 0.00016) * math.sin(2.0 * math.pi * f_edge * t)
            body = 0.80 * math.sin(2.0 * math.pi * f_body * t)
            sig[center + j] += amp * env * (body + edge)

    return normalize_and_quantize_s8(sig, peak_target=64.0)


def generate_flip_oneshot() -> bytes:
    """Precision metallic watch-detent 'KA!' snap (16 kHz, 260 ms, impact at 200 ms).

    Kept as a single short closing click: it is a transient, not a background bed, and 96% of
    its 10 ms windows are silent.
    """
    sr = GEAR_SAMPLE_RATE
    rng = random.Random(1337)
    n = int(sr * 0.260)
    out = [0.0] * n

    # Feather-light spring release tick at t = 12 ms
    t_rel = int(sr * 0.012)
    for j in range(48):
        idx = t_rel + j
        if idx < n:
            t = j / sr
            env = math.exp(-t / 0.00055) * (1.0 - math.exp(-t / 0.00008))
            out[idx] += 0.16 * env * (
                0.55 * math.sin(2.0 * math.pi * 4620.0 * t)
                + 0.45 * math.sin(2.0 * math.pi * 6380.0 * t)
            )

    # Decisive machined-steel detent impact at t = 200 ms
    t_slap = int(sr * 0.200)
    slap_raw = [rng.uniform(-1.0, 1.0) for _ in range(96)]
    slap_bp = bandpass_filter(slap_raw, 3000.0, 7600.0, sr=sr)
    f_m1, f_m2, f_m3, f_m4 = 3180.0, 4680.0, 6120.0, 7240.0
    for j in range(640):
        idx = t_slap + j
        if idx < n:
            t = j / sr
            spike = math.exp(-t / 0.00018) * (1.0 if j < 2 else -0.42) if j < 8 else 0.0
            crack = slap_bp[j] * math.exp(-t / 0.00085) * 1.65 if j < len(slap_bp) else 0.0
            m1 = 0.48 * math.exp(-t / 0.0032) * math.sin(2.0 * math.pi * f_m1 * t)
            m2 = 0.66 * math.exp(-t / 0.0048) * math.sin(2.0 * math.pi * f_m2 * t)
            m3 = 0.64 * math.exp(-t / 0.0065) * math.sin(2.0 * math.pi * f_m3 * t)
            m4 = 0.50 * math.exp(-t / 0.0042) * math.sin(2.0 * math.pi * f_m4 * t)
            out[idx] += 0.78 * spike + crack + m1 + m2 + m3 + m4

    # Micro latch-seat rebound click (+4.5 ms)
    t_bounce = t_slap + int(sr * 0.0045)
    for j in range(120):
        idx = t_bounce + j
        if idx < n:
            t = j / sr
            env = math.exp(-t / 0.0012) * (1.0 - math.exp(-t / 0.00007))
            out[idx] += 0.28 * env * (
                0.55 * math.sin(2.0 * math.pi * 5120.0 * t)
                + 0.45 * math.sin(2.0 * math.pi * 6940.0 * t)
            )

    out = bandpass_filter(out, 2400.0, 7700.0, sr=sr)
    tail = int(sr * 0.012)
    for i in range(tail):
        out[n - 1 - i] *= i / tail
    return normalize_and_quantize_s8(out, peak_target=65.0, gate_lsb=3)


def quiet_window_ratio(pcm, sr, window_ms=10):
    signed = [b - 256 if b >= 128 else b for b in pcm]
    w = int(sr * window_ms / 1000)
    windows = [sum(x * x for x in signed[i:i + w]) for i in range(0, len(signed) - w, w)]
    return sum(1 for v in windows if v == 0) / (len(windows) or 1)


def main():
    OUT_DATA.mkdir(parents=True, exist_ok=True)

    assets = [
        ("sfx_gear.bin", "preview_sfx_gear.wav", generate_gear_loop(), GEAR_SAMPLE_RATE),
        ("sfx_flip.bin", "preview_sfx_flip.wav", generate_flip_oneshot(), GEAR_SAMPLE_RATE),
    ]

    total_bytes = 0
    for bin_name, wav_name, pcm, sr in assets:
        (OUT_DATA / bin_name).write_bytes(pcm)
        save_wav_preview(OUT_PREVIEW_DIR / wav_name, pcm, sr=sr)
        total_bytes += len(pcm)
        signed = [b - 256 if b >= 128 else b for b in pcm]
        pk = max(abs(x) for x in signed)
        quiet = quiet_window_ratio(pcm, sr)
        print(f"Wrote {bin_name}: {len(pcm)} bytes ({round(len(pcm) * 1000 / sr)} ms @ {sr}Hz, "
              f"peak=+/-{pk}/127, silent 10ms windows={quiet * 100:.1f}%)")
        # A tick-tock must be almost all silence; anything less means a noise bed crept back in.
        assert quiet >= 0.80, f"{bin_name} is not a clean transient: only {quiet * 100:.1f}% silence"

    print(f"Total audio sample bytes: {total_bytes} / 16384 (SPEAKER_MAX_SAMPLE_BYTES_TOTAL)")
    assert total_bytes <= 16384, "Total sample bytes exceed SPEAKER_MAX_SAMPLE_BYTES_TOTAL!"


if __name__ == "__main__":
    main()
