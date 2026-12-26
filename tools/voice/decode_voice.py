import struct
import sys
import wave

SAMPLE_RATE = 16000
SUBBANDS = 8
BLOCKS = 16
BITPOOL = 14
CONFIG_BYTE = 0x31
REPORT_ID = 0x1E
FIRST_HALF_PREFIX = bytes([REPORT_ID, 0xAA, 0x55])
SECOND_HALF_PREFIX = bytes([REPORT_ID, 0x55])
LOUDNESS_OFFSETS_16K = (-2, 0, 0, 0, 0, 0, 0, 1)
EXTRA_PRECISION_BITS = 2
STAGE_SHIFT = 15

PROTO_EVEN = (
    0, -1484, -17826, 17825, 1483, -42, -2105, -21754, 13942, 916,
    -90, -2742, -25579, 10243, 432, -146, -3342, -29150, 6844, 46,
    -216, -3842, -32314, 3837, -237, -299, -4170, -34935, 1288, -424,
    -388, -4253, -36898, -767, -523, -468, -4016, -38114, -2322, -552,
)
PROTO_ODD = (
    -528, -3392, -38524, -3392, -528, -552, -2322, -38114, -4016, -468,
    -523, -767, -36898, -4253, -388, -424, 1288, -34935, -4170, -299,
    -237, 3837, -32314, -3842, -216, 46, 6844, -29150, -3342, -146,
    432, 10243, -25579, -2742, -90, 916, 13942, -21754, -2105, -42,
)
SYNTHESIS_MATRIX = (
    (5792, -5793, -5793, 5792, 5792, -5793, -5793, 5792),
    (4551, -8035, 1598, 6811, -6812, -1599, 8034, -4552),
    (3134, -7569, 7568, -3135, -3135, 7568, -7569, 3134),
    (1598, -4552, 6811, -8035, 8034, -6812, 4551, -1599),
    (0, 0, 0, 0, 0, 0, 0, 0),
    (-1599, 4551, -6812, 8034, -8035, 6811, -4552, 1598),
    (-3135, 7568, -7569, 3134, 3134, -7569, 7568, -3135),
    (-4552, 8034, -1599, -6812, 6811, 1598, -8035, 4551),
    (-5793, 5792, 5792, -5793, -5793, 5792, 5792, -5793),
    (-6812, 1598, 8034, 4551, -4552, -8035, -1599, 6811),
    (-7569, -3135, 3134, 7568, 7568, 3134, -3135, -7569),
    (-8035, -6812, -4552, -1599, 1598, 4551, 6811, 8034),
    (-8192, -8192, -8192, -8192, -8192, -8192, -8192, -8192),
    (-8035, -6812, -4552, -1599, 1598, 4551, 6811, 8034),
    (-7569, -3135, 3134, 7568, 7568, 3134, -3135, -7569),
    (-6812, 1598, 8034, 4551, -4552, -8035, -1599, 6811),
)


def main():
    log_path, wav_path = sys.argv[1], sys.argv[2]
    frames = frames_from_log(log_path)
    pcm = decode_frames(frames)
    write_wav(wav_path, pcm)
    print(f"{len(frames)} frames, {len(pcm)} samples, {len(pcm) / SAMPLE_RATE:.2f} s -> {wav_path}")


def frames_from_log(path):
    frames = []
    pending = None
    for report in read_reports(path):
        if len(report) != 21 or report[0] != REPORT_ID:
            continue
        if report.startswith(FIRST_HALF_PREFIX) and report[4] == 0:
            pending = (report[3], report[5:])
            continue
        if pending and report.startswith(SECOND_HALF_PREFIX) and report[2:4] == bytes([pending[0], 1]):
            frames.append(pending[1] + report[4:])
        pending = None
    return frames


def read_reports(path):
    with open(path) as log:
        for line in log:
            if "REPORT" in line and ": " in line:
                yield bytes(int(token, 16) for token in line.split(": ", 1)[1].split())


def decode_frames(frames):
    synthesis = SynthesisState()
    pcm = []
    for frame in frames:
        if crc8(bytes([CONFIG_BYTE, BITPOOL]) + frame[1:5], 48) != frame[0]:
            pcm.extend([0] * (BLOCKS * SUBBANDS))
            continue
        for subband_samples in dequantise(frame):
            pcm.extend(synthesis.run(subband_samples))
    return pcm


def crc8(data, bit_count):
    crc = 0x0F
    for index in range(bit_count):
        bit = (data[index // 8] >> (7 - index % 8)) & 1
        feedback = ((crc >> 7) & 1) ^ bit
        crc = (crc << 1) & 0xFF
        if feedback:
            crc ^= 0x1D
    return crc


def dequantise(frame):
    reader = BitReader(frame[1:])
    scale_factors = [reader.read(4) for _ in range(SUBBANDS)]
    bits = allocate_bits(scale_factors)
    for _ in range(BLOCKS):
        yield [
            reconstruct(reader.read(bits[sb]), bits[sb], scale_factors[sb]) if bits[sb] else 0
            for sb in range(SUBBANDS)
        ]


def reconstruct(level, bit_count, scale_factor):
    shift = scale_factor + 1 + EXTRA_PRECISION_BITS
    return (((level << 1) | 1) << shift) // ((1 << bit_count) - 1) - (1 << shift)


def allocate_bits(scale_factors):
    need = [bit_need(sf, offset) for sf, offset in zip(scale_factors, LOUDNESS_OFFSETS_16K)]
    bit_slice = max(need) + 1
    bit_count = 0
    slice_count = 0
    while True:
        bit_slice -= 1
        bit_count += slice_count
        slice_count = sum(
            2 if n == bit_slice + 1 else 1 if bit_slice + 1 < n < bit_slice + 16 else 0
            for n in need
        )
        if bit_count + slice_count >= BITPOOL:
            break
    if bit_count + slice_count == BITPOOL:
        bit_count += slice_count
        bit_slice -= 1
    bits = [0 if n < bit_slice + 2 else min(n - bit_slice, 16) for n in need]
    for sb in range(SUBBANDS):
        if bit_count >= BITPOOL:
            break
        if 2 <= bits[sb] < 16:
            bits[sb] += 1
            bit_count += 1
        elif need[sb] == bit_slice + 1 and BITPOOL > bit_count + 1:
            bits[sb] = 2
            bit_count += 2
    for sb in range(SUBBANDS):
        if bit_count >= BITPOOL:
            break
        if bits[sb] < 16:
            bits[sb] += 1
            bit_count += 1
    return bits


def bit_need(scale_factor, offset):
    if scale_factor == 0:
        return -5
    loudness = scale_factor - offset
    return loudness // 2 if loudness > 0 else loudness


def clamp(sample):
    return max(-32768, min(32767, sample))


def write_wav(path, pcm):
    with wave.open(path, "wb") as out:
        out.setnchannels(1)
        out.setsampwidth(2)
        out.setframerate(SAMPLE_RATE)
        out.writeframes(struct.pack(f"<{len(pcm)}h", *pcm))


class SynthesisState:
    def __init__(self):
        self.history = [0] * 170
        self.offsets = [10 * i + 10 for i in range(16)]

    def run(self, subband_samples):
        history, offsets = self.history, self.offsets
        for i in range(16):
            offsets[i] -= 1
            if offsets[i] < 0:
                offsets[i] = 159
                history[160:169] = history[0:9]
            row = SYNTHESIS_MATRIX[i]
            history[offsets[i]] = sum(row[sb] * subband_samples[sb] for sb in range(SUBBANDS)) >> STAGE_SHIFT
        output = []
        for i in range(SUBBANDS):
            even, odd = offsets[i], offsets[(i + 8) & 0xF]
            taps = 5 * i
            total = sum(
                history[even + 2 * t] * PROTO_EVEN[taps + t] + history[odd + 2 * t + 1] * PROTO_ODD[taps + t]
                for t in range(5)
            )
            output.append(clamp(total >> STAGE_SHIFT))
        return output


class BitReader:
    def __init__(self, data):
        self.data = data
        self.position = 0

    def read(self, count):
        value = 0
        for _ in range(count):
            byte = self.data[self.position // 8]
            value = (value << 1) | ((byte >> (7 - self.position % 8)) & 1)
            self.position += 1
        return value


if __name__ == "__main__":
    main()
