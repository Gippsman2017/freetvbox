import json
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

WIDTH = 1280
HEIGHT = 720
BACKGROUND = (11, 15, 23)
TITLE_COLOUR = (255, 255, 255)
SUBTITLE_COLOUR = (154, 164, 178)
FONT = Path(__file__).resolve().parent.parent / 'ui/fonts/Figtree-Bold.ttf'


def main(segments_path, out_folder):
    out = Path(out_folder)
    out.mkdir(parents=True, exist_ok=True)
    for segment in json.loads(Path(segments_path).read_text()):
        card(segment['title'], segment.get('subtitle', '')).save(out / segment['card'])


def card(title, subtitle):
    image = Image.new('RGB', (WIDTH, HEIGHT), BACKGROUND)
    draw = ImageDraw.Draw(image)
    title_font = fitted_font(draw, title, 84, WIDTH - 160)
    subtitle_font = fitted_font(draw, subtitle, 36, WIDTH - 160)
    centred(draw, title, title_font, HEIGHT // 2 - 50, TITLE_COLOUR)
    if subtitle:
        centred(draw, subtitle, subtitle_font, HEIGHT // 2 + 60, SUBTITLE_COLOUR)
    return image


def fitted_font(draw, text, size, width):
    font = ImageFont.truetype(str(FONT), size)
    while size > 18 and draw.textlength(text, font=font) > width:
        size -= 2
        font = ImageFont.truetype(str(FONT), size)
    return font


def centred(draw, text, font, middle, colour):
    left, top, right, bottom = draw.textbbox((0, 0), text, font=font)
    draw.text(((WIDTH - (right - left)) / 2 - left, middle - (bottom - top) / 2 - top), text,
              font=font, fill=colour)


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
