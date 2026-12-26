import math
import random
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

SAMPLE_RATE = 16000
FRAME_SAMPLES = 128
FRAME_COUNT = 522
TOTAL_SAMPLES = FRAME_COUNT * FRAME_SAMPLES
SOURCE = Path(__file__).with_name('abc-elevenlabs.mp3')
WORD_COUNT = 3
WORD_RMS = 200
WORD_GAP_FRAMES = 20
SPEECH_START_SAMPLE = 200 * FRAME_SAMPLES
SPEECH_END_SAMPLE = 444 * FRAME_SAMPLES
LOUDEST_FRAME_RMS = 5800
NOISE_FLOOR_RMS = 18
CLICK_START_SAMPLE = 520 * FRAME_SAMPLES + 16
CLICK_SAMPLES = 48
CLICK_PEAK = 24000
SBC_FRAME_BYTES = 36
SBC_HEADER = bytes([0x9C, 0x31, 0x0E])
FIRST_HALF_BYTES = 16


def main():
    output = Path(sys.argv[1])
    words = spoken_words(SOURCE)
    if len(words) != WORD_COUNT:
        sys.exit(f'{SOURCE} has {len(words)} words, not {WORD_COUNT}')
    with tempfile.TemporaryDirectory() as folder:
        pcm = mixed_clip(words)
        frames = sbc_frames(Path(folder), pcm)
    output.write_bytes(remote_reports(frames))
    print(f'{output}: {len(frames)} frames')


def spoken_words(source):
    pcm = run_ffmpeg(['-i', str(source), '-ar', str(SAMPLE_RATE), '-ac', '1', '-f', 's16le', '-'])
    samples = list(struct.unpack(f'<{len(pcm) // 2}h', pcm))
    loud = [frame_rms(samples, frame) >= WORD_RMS for frame in range(len(samples) // FRAME_SAMPLES)]
    return [samples[first * FRAME_SAMPLES:(last + 1) * FRAME_SAMPLES]
            for first, last in loud_runs(loud)]


def loud_runs(loud):
    runs = []
    for frame, is_loud in enumerate(loud):
        if not is_loud:
            continue
        if runs and frame - runs[-1][1] <= WORD_GAP_FRAMES:
            runs[-1][1] = frame
        else:
            runs.append([frame, frame])
    return runs


def frame_rms(samples, frame):
    window = samples[frame * FRAME_SAMPLES:(frame + 1) * FRAME_SAMPLES]
    return math.sqrt(sum(sample * sample for sample in window) / FRAME_SAMPLES)


def mixed_clip(words):
    gain = LOUDEST_FRAME_RMS / max(loudest_frame_rms(word) for word in words)
    random.seed(1)
    signal = [random.gauss(0, NOISE_FLOOR_RMS) for _ in range(TOTAL_SAMPLES)]
    spoken = sum(len(word) for word in words)
    gap = (SPEECH_END_SAMPLE - SPEECH_START_SAMPLE - spoken) // (len(words) - 1)
    start = SPEECH_START_SAMPLE
    for word in words:
        for offset, sample in enumerate(word):
            signal[start + offset] += sample * gain
        start += len(word) + gap
    for offset in range(CLICK_SAMPLES):
        sign = 1 if offset % 2 == 0 else -1
        signal[CLICK_START_SAMPLE + offset] += sign * CLICK_PEAK * math.exp(-offset / 12)
    return struct.pack(f'<{TOTAL_SAMPLES}h', *[clamp(sample) for sample in signal])


def sbc_frames(folder, pcm):
    source = folder / 'clip.pcm'
    source.write_bytes(pcm)
    sbc = run_ffmpeg(['-f', 's16le', '-ar', str(SAMPLE_RATE), '-ac', '1', '-i', str(source),
                      '-c:a', 'sbc', '-b:a', '36k', '-f', 'sbc', '-'])
    frames = [sbc[i:i + SBC_FRAME_BYTES] for i in range(0, len(sbc), SBC_FRAME_BYTES)]
    if any(frame[:3] != SBC_HEADER for frame in frames):
        sys.exit('ffmpeg did not write 16 kHz mono SBC frames with bitpool 14')
    return [frame[3:] for frame in frames[:FRAME_COUNT]]


def remote_reports(frames):
    reports = bytearray()
    for number, frame in enumerate(frames):
        sequence = number & 0xFF
        reports += bytes([0x1E, 0xAA, 0x55, sequence, 0x00]) + frame[:FIRST_HALF_BYTES]
        reports += bytes([0x1E, 0x55, sequence, 0x01]) + frame[FIRST_HALF_BYTES:]
    return bytes(reports)


def run_ffmpeg(arguments):
    return subprocess.run(['ffmpeg', '-v', 'error', '-y', *arguments], check=True,
                          capture_output=True).stdout


def loudest_frame_rms(samples):
    step = FRAME_SAMPLES // 4
    windows = (samples[i:i + FRAME_SAMPLES] for i in range(0, len(samples) - FRAME_SAMPLES, step))
    return max(math.sqrt(sum(sample * sample for sample in window) / FRAME_SAMPLES)
               for window in windows)


def clamp(sample):
    return max(-32768, min(32767, int(round(sample))))


if __name__ == '__main__':
    main()
