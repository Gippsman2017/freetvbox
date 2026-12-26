import json
import subprocess
import sys

import numpy as np
import soundfile
from PIL import Image, ImageDraw, ImageFont

from listen import compare
from render import LEAD_IN
from sampler import RATE
from scores import HITS, SCENES

FPS = 50
FRAME_MS = 1000 / FPS
SIZE = (1280, 720)
CARD_FRAMES = 60
GAP_FRAMES = 25
CLIP_FRAMES = 345
FIRST_FRAME_SHOWS_MS = 20
CHIPS = ('#3ba4ff', '#f28c28', '#f5c542', '#f2f5f7')


def main(sounds, clips, font, path, *wanted):
    picture, sound, starts = assemble(wanted or list(SCENES), sounds, clips, font)
    soundfile.write(f'{path}.wav', sound, RATE, subtype='PCM_24')
    encode(picture, f'{path}.wav', path)
    report(path, starts)


def assemble(scenes, sounds, clips, font):
    black = np.zeros((SIZE[1], SIZE[0], 3), np.uint8)
    frames = []
    sound = np.zeros((round(len(scenes) * (CARD_FRAMES + CLIP_FRAMES + GAP_FRAMES) * RATE / FPS), 2))
    starts = {}
    for scene in scenes:
        frames += [card(titled(scene), font)] * CARD_FRAMES
        zero_ms = len(frames) * FRAME_MS - FIRST_FRAME_SHOWS_MS
        starts[scene] = zero_ms
        frames += list(read_clip(f'{clips}/kids-intro-{scene}.mp4')[:CLIP_FRAMES])
        frames += [black] * GAP_FRAMES
        ditty, _ = soundfile.read(f'{sounds}/{scene}.wav', always_2d=True)
        begin = round(zero_ms * RATE / 1000) - LEAD_IN
        part = ditty[:len(sound) - begin]
        sound[begin:begin + len(part)] += part
    return frames, sound, starts


def titled(scene):
    if scene == 'ring-a-ring':
        return "Ring a ring o' roses"
    return scene.replace('-', ' ').capitalize()


def card(title, font):
    image = Image.new('RGB', SIZE, '#0b1117')
    draw = ImageDraw.Draw(image)
    draw.text((640, 330), title, font=ImageFont.truetype(font, 110), fill='#f2f5f7', anchor='mm')
    for i, colour in enumerate(CHIPS):
        left = 640 - 146 + i * 76
        draw.rounded_rectangle((left, 440, left + 64, 488), 8, fill=colour)
    return np.asarray(image)


def read_clip(path):
    raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', path, '-vf',
                          'scale=in_color_matrix=bt709:in_range=tv', '-f', 'rawvideo', '-pix_fmt',
                          'rgb24', '-'], capture_output=True, check=True).stdout
    return np.frombuffer(raw, np.uint8).reshape(-1, SIZE[1], SIZE[0], 3)


def encode(frames, sound, path):
    command = ['ffmpeg', '-v', 'error', '-y', '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-s',
               '1280x720', '-r', str(FPS), '-i', '-', '-i', sound, '-vf',
               'scale=out_color_matrix=bt709:out_range=tv,format=yuv420p', '-c:v', 'libx264',
               '-preset', 'slow', '-crf', '17', '-profile:v', 'high', '-level', '4.0', '-g', '50',
               '-colorspace', 'bt709', '-color_primaries', 'bt709', '-color_trc', 'bt709',
               '-color_range', 'tv', '-c:a', 'aac', '-b:a', '192k', '-ar', '48000',
               '-movflags', '+faststart', path]
    writer = subprocess.Popen(command, stdin=subprocess.PIPE)
    for frame in frames:
        writer.stdin.write(frame.tobytes())
    writer.stdin.close()
    if writer.wait():
        raise SystemExit('ffmpeg failed')


def report(path, starts):
    heard = f'{path}.heard.wav'
    subprocess.run(['ffmpeg', '-v', 'error', '-y', '-i', path, '-c:a', 'pcm_f32le', heard],
                   check=True)
    sound, _ = soundfile.read(heard, always_2d=True)
    rows = []
    for scene, zero_ms in starts.items():
        part = sound[round((zero_ms - 400) * 48):round((zero_ms + 5200) * 48)]
        rows += [(scene, *row) for row in compare(part, HITS[scene], 400)]
    streams = subprocess.run(['ffprobe', '-v', 'error', '-show_entries',
                              'stream=codec_name,pix_fmt,start_time,duration,bit_rate', '-of',
                              'json', path], capture_output=True, text=True, check=True).stdout
    print(path, [tuple(s.get(k) for k in ('codec_name', 'pix_fmt', 'start_time', 'duration',
                                         'bit_rate')) for s in json.loads(streams)['streams']])
    print(f'  peak {np.abs(sound).max():.2f}')
    for scene, at, name, found, _ in rows:
        gap = 'none' if found is None else f'{found - at:+.0f}'
        print(f'  | {scene} | {name} | {at} | {gap} |')


if __name__ == '__main__':
    main(*sys.argv[1:])
