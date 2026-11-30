#!/usr/bin/env python3
"""Scores a --record-playout pair offline: the reference one side sent (<side>-sent.wav) against
what the other side played out (<peer>-played.wav).

    score_playout.py REFERENCE.wav DEGRADED.wav [--skip SECONDS] [--max-lag SECONDS]

Prints one greppable line:

    SCORE lag_ms=... seconds=... snr_db=... pesq_wb=...

- lag_ms: the playout delay found by cross-correlation (the degraded file is cut to line up).
- snr_db: a plain waveform SNR over the aligned window (needs only numpy). Meaningful for the CLI's
  sine source; for speech prefer PESQ.
- pesq_wb: ITU-T P.862.2 wide-band MOS-LQO (1.0-4.64) on 16 kHz downsampled audio, when the
  `pesq` package is importable (`pip install numpy pesq`), else NA. Score speech, not the sine:
  feed the call a speech file with the CLI's --audio-source (run-quality-matrix.sh makes one with
  macOS `say`). ViSQOL would slot in here too; it has no pip/brew package for macOS today.

Exit code 0 when it printed a line, 2 when numpy is missing (the caller treats the score as NA).
"""

import argparse
import sys
import wave

try:
    import numpy as np
except ImportError:  # pragma: no cover - depends on the host
    print("SCORE lag_ms=NA seconds=NA snr_db=NA pesq_wb=NA (numpy missing: pip install numpy pesq)")
    sys.exit(2)


def read_mono(path):
    with wave.open(path, "rb") as w:
        if w.getsampwidth() != 2:
            raise SystemExit(f"{path}: need 16-bit PCM")
        rate = w.getframerate()
        channels = w.getnchannels()
        data = np.frombuffer(w.readframes(w.getnframes()), dtype="<i2").astype(np.float64)
    if channels > 1:
        data = data[::channels]
    return data / 32768.0, rate


def find_lag(reference, degraded, rate, max_lag_s):
    """Delay (samples) of `degraded` behind `reference`, by FFT cross-correlation on a 4 kHz copy."""
    step = max(1, rate // 4000)
    ref = reference[::step]
    deg = degraded[::step]
    n = 1
    while n < len(ref) + len(deg):
        n *= 2
    corr = np.fft.irfft(np.fft.rfft(deg, n) * np.conj(np.fft.rfft(ref, n)), n)
    max_lag = int(max_lag_s * rate / step)
    window = corr[: max_lag + 1]
    return int(np.argmax(window)) * step


def lowpass_decimate(x, factor):
    """Windowed-sinc low-pass then keep every `factor`-th sample (48 kHz -> 16 kHz for factor 3)."""
    taps = 129
    cutoff = 0.9 / factor  # of Nyquist
    n = np.arange(taps) - (taps - 1) / 2
    h = cutoff * np.sinc(cutoff * n) * np.hamming(taps)
    h /= h.sum()
    return np.convolve(x, h, mode="same")[::factor]


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("reference")
    parser.add_argument("degraded")
    parser.add_argument("--skip", type=float, default=2.0, help="seconds of the aligned start to ignore (call set-up)")
    parser.add_argument("--max-lag", type=float, default=1.5, help="largest playout delay to search, seconds")
    args = parser.parse_args()

    reference, rate = read_mono(args.reference)
    degraded, degraded_rate = read_mono(args.degraded)
    if rate != degraded_rate:
        raise SystemExit("sample rates differ")

    lag = find_lag(reference, degraded, rate, args.max_lag)
    degraded = degraded[lag:]
    length = min(len(reference), len(degraded))
    skip = int(args.skip * rate)
    if length - skip < rate:
        print(f"SCORE lag_ms={lag * 1000.0 / rate:.1f} seconds=0 snr_db=NA pesq_wb=NA (too short)")
        return 0
    ref = reference[skip:length]
    deg = degraded[skip:length]

    noise = ref - deg
    signal_power = float(np.mean(ref * ref))
    noise_power = float(np.mean(noise * noise))
    snr = 10.0 * np.log10(signal_power / noise_power) if noise_power > 0 and signal_power > 0 else float("inf")

    pesq_text = "NA"
    try:
        from pesq import pesq  # type: ignore

        factor = rate // 16000
        if factor * 16000 == rate:
            ref16 = lowpass_decimate(ref, factor)
            deg16 = lowpass_decimate(deg, factor)
            pesq_text = f"{pesq(16000, ref16, deg16, 'wb'):.3f}"
    except ImportError:
        pass
    except Exception as error:  # PESQ refuses silence ("No utterances detected")
        pesq_text = "NA"
        print(f"score_playout: pesq failed: {error}", file=sys.stderr)

    print(f"SCORE lag_ms={lag * 1000.0 / rate:.1f} seconds={len(ref) / rate:.2f} snr_db={snr:.2f} pesq_wb={pesq_text}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
