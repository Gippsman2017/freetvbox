import sys

RATES = [32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384, 448, 512, 576, 640]
SAMPLE_RATES = [48000, 44100, 32000]
FRAMES_THE_PLAYER_NEEDS = 4
FRAMES_BEFORE_THE_PICTURE = 2


def main():
    if sys.argv[2].endswith('.ac3'):
        compare(*(open(name, 'rb').read() for name in sys.argv[1:]))
        return
    sounds = list(sound_packets(open(sys.argv[1], 'rb').read(), int(sys.argv[2], 16)))
    counts = [frames_in(sound) for sound in sounds]
    short = sum(count < FRAMES_THE_PLAYER_NEEDS for count in counts[:-1])
    print(f'first {counts[0] >= FRAMES_THE_PLAYER_NEEDS} short {short} frames {sum(counts)}')


def compare(before, after):
    lost = frames_in(before) - frames_in(after)
    whole = after and before.endswith(after) and lost <= FRAMES_BEFORE_THE_PICTURE
    print(f'{"unchanged" if whole else "changed"}, {lost} frames left out')


def sound_packets(stream, wanted):
    sound = b''
    for at in range(0, len(stream) - 187, 188):
        packet = stream[at:at + 188]
        if (packet[1] & 31) << 8 | packet[2] != wanted or not packet[3] & 16:
            continue
        body = packet[5 + packet[4]:] if packet[3] & 32 else packet[4:]
        if packet[1] & 64:
            if sound:
                yield sound[9 + sound[8]:]
            sound = b''
        sound += body
    yield sound[9 + sound[8]:]


def frames_in(sound):
    at = count = 0
    while at < len(sound):
        if sound[at:at + 2] != b'\x0b\x77':
            raise SystemExit(f'no frame at {at} of {len(sound)}')
        at += frame_bytes(sound[at + 4])
        count += 1
    return count


def frame_bytes(code):
    rate, place = SAMPLE_RATES[code >> 6], code & 63
    words = RATES[place >> 1] * 1000 * 1536 // rate // 16
    return 2 * (words + (place & 1 if rate == 44100 else 0))


main()
