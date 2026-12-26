FIRST_LETTER_UP = 276
MOTIF_STEP = 95
WORDS = {'wobbly-tower': 2820, 'leapfrog': 2660}
USUAL_WORDS = 2720


def wobbly_tower(band):
    for at, note in ((300, 'F4'), (560, 'A4'), (820, 'C5')):
        band.pluck(at, note, 0.95)
        band.thump(at, 0.6)
    band.bass(300, 'F2')
    band.bass(820, 'F2')
    band.tune(1200, 'F5', 0.75)
    for at, note, strength in ((1398, 'E5', 0.7), (1634, 'G5', 0.8), (1817, 'A#5', 0.9)):
        band.tune(at, note, strength, 120)
    band.bass(1398, 'C3', 0.7)
    band.tune(1984, 'C6', 0.9, 170)
    for at, note in ((2240, 'F5'), (2330, 'D5'), (2420, 'A#4'), (2520, 'G4')):
        band.pluck(at, note, 0.95, 200)
    band.thump(2520, 0.7)


def swing(band):
    for at, note in ((65, 'C4'), (185, 'F4'), (265, 'A4'), (304, 'C5')):
        band.pluck(at, note, 0.6, 180)
    for at, note, length in ((460, 'C5', 170), (673, 'D5', 80), (780, 'F5', 240),
                             (1100, 'C5', 170), (1313, 'E5', 80), (1420, 'G5', 250)):
        band.tune(at, note, 0.65 if length < 100 else 0.85, length)
    band.bass(460, 'F2')
    band.strum(780, 'Bb', 0.45)
    band.bass(1100, 'C3')
    band.strum(1420, 'C7', 0.45)
    band.bass(1760, 'A#2', 0.95)
    band.clap(1760, 0.55)
    for at, note in ((1760, 'D5'), (1930, 'F5'), (2026, 'A#5'), (2120, 'G5')):
        band.tune(at, note, 0.8, 85)
    band.tune(2200, 'C6', 0.9, 170)
    for at, note in ((2440, 'C4'), (2460, 'E4'), (2500, 'G4'), (2520, 'A#4')):
        band.pluck(at, note, 0.85, 200)


def leapfrog(band):
    for at, note in ((165, 'C5'), (290, 'D5'), (415, 'F5'), (540, 'G5')):
        band.tune(at, note, 0.7, 60)
    for at, note in ((720, 'A4'), (810, 'G4'), (900, 'F4')):
        band.pluck(at, note, 0.8, 200)
    band.bass(900, 'F2')
    for at, note in ((1200, 'A4'), (1420, 'C5'), (1640, 'F5'), (1860, 'A5')):
        band.tune(at, note, 0.8, 110)
    for at, low in ((1420, 'F2'), (1860, 'F2')):
        band.bass(at, low, 0.75)
    band.tune(2120, 'C6', 0.95, 230)
    band.strum(2120, 'C7', 0.6)
    band.thump(2120, 0.7)


def seesaw(band):
    band.pluck(88, 'C4', 0.6)
    band.pluck(300, 'F4', 0.9)
    band.thump(300, 0.6)
    band.tune(620, 'C5', 0.85, 130)
    band.bass(620, 'F2')
    band.tune(840, 'A5', 0.85, 130)
    band.tune(1060, 'C5', 0.75, 130)
    band.bass(1060, 'F2', 0.65)
    band.tune(1280, 'A5', 0.75, 130)
    band.tune(1500, 'C5', 0.8, 130)
    band.bass(1850, 'A#2', 1)
    band.clap(1850, 0.6)
    band.tune(1900, 'C6', 0.95, 230)
    band.pluck(2380, 'A#4', 0.85, 200)
    band.tune(2440, 'G5', 0.8, 110)
    band.thump(2440, 0.6)


def ring_a_ring(band):
    for at, note in ((84, 'C4'), (126, 'F4'), (170, 'A4'), (214, 'C5')):
        band.pluck(at, note, 0.55, 160)
    for at, note in ((510, 'F5'), (740, 'A5'), (970, 'G5'), (1200, 'A#5'), (1430, 'A5')):
        band.tune(at, note, 0.8, 120)
    for at, low in ((510, 'F2'), (970, 'C3'), (1430, 'F2')):
        band.bass(at, low, 0.75)
    band.strum(1660, 'C7', 0.55, 260)
    band.tune(1860, 'C6', 0.9, 170)
    for at, note in ((2100, 'A#4'), (2140, 'G4'), (2190, 'E4'), (2230, 'C4')):
        band.pluck(at, note, 0.9, 220)
    band.thump(2230, 0.6)


def skipping_rope(band):
    for at, note in ((88, 'C4'), (163, 'F4'), (228, 'A4')):
        band.pluck(at, note, 0.55, 160)
    for at, note in ((840, 'C5'), (1180, 'D5'), (1468, 'F5'), (1723, 'G5')):
        band.tune(at, note, 0.85, 120)
        band.block(at, 0.65)
    for at, low in ((840, 'F2'), (1468, 'A#2')):
        band.bass(at, low, 0.75)
    for at, note in ((950, 'A4'), (1272, 'A#4'), (1548, 'D5')):
        band.pluck(at, note, 0.5, 120)
    band.tune(1953, 'A#5', 0.9, 110)
    band.thump(2103, 0.95)
    band.bass(2103, 'C3', 0.95)
    for at, note in ((2413, 'C4'), (2433, 'E4'), (2473, 'G4'), (2513, 'A#4')):
        band.pluck(at, note, 0.85, 200)


def tug_of_war(band):
    for at, note in ((88, 'C4'), (141, 'F4'), (196, 'A4'), (228, 'C5')):
        band.pluck(at, note, 0.55, 160)
    for at, note, low in ((480, 'C5', 'F2'), (780, 'A5', None), (1080, 'C5', 'F2'),
                          (1360, 'D5', 'A#2')):
        band.tune(at, note, 0.85, 170)
        if low:
            band.bass(at, low, 0.95, 220)
    for i in range(5):
        band.pluck(1560 + 72 * i, 'E5' if i % 2 else 'G5', 0.4 + 0.1 * i, 70)
    band.tune(1920, 'C6', 0.95, 230)
    band.clap(1920, 0.6)
    for at, note in ((2300, 'C4'), (2360, 'E4'), (2370, 'G4'), (2440, 'A#4')):
        band.pluck(at, note, 0.85, 200)


def kite(band):
    band.pluck(88, 'C4', 0.55)
    band.pluck(207, 'F4', 0.6)
    for at, note in ((400, 'F4'), (640, 'G4'), (880, 'A4')):
        band.pluck(at, note, 0.8, 200)
    band.bass(400, 'F2', 0.7)
    band.tune(1000, 'C5', 0.85, 210)
    band.tune(1240, 'F5', 0.85, 210)
    band.bass(1240, 'A#2', 0.75)
    band.tune(1520, 'A5', 0.9, 420)
    band.strum(1520, 'F', 0.5, 240)
    band.tune(2020, 'C6', 0.95, 170)
    band.block(2020, 0.7)
    for at, note in ((2320, 'A#4'), (2360, 'G4'), (2400, 'E4'), (2480, 'C4')):
        band.pluck(at, note, 0.85, 200)


def motif(band, words):
    at = [words + FIRST_LETTER_UP + n * MOTIF_STEP for n in range(13)]
    band.bass(words, 'C3', 0.9)
    for n, note, strength, length in ((0, 'C5', 0.9, 160), (2, 'F5', 0.8, 80), (3, 'D5', 0.9, 160),
                                      (5, 'G5', 0.88, 80), (6, 'F5', 1, 430)):
        band.tune(at[n], note, strength, length)
        if n in (0, 3, 6):
            band.bell(at[n], note, strength * 0.9, 500 if n == 6 else 250)
    band.bass(at[0], 'F2', 0.9)
    band.bass(at[6], 'F2', 0.95, 220)
    band.strum(at[6], 'F', 0.75, 420)
    band.clap(at[9], 0.7)
    band.bass(at[12], 'F2', 0.95, 200)
    band.bell(at[12], 'F5', 0.75, 900)


SCENES = {'wobbly-tower': wobbly_tower, 'leapfrog': leapfrog, 'seesaw': seesaw,
          'ring-a-ring': ring_a_ring, 'skipping-rope': skipping_rope, 'tug-of-war': tug_of_war,
          'swing': swing, 'kite': kite}


def play(band, scene):
    SCENES[scene](band)
    motif(band, words_of(scene))


def words_of(scene):
    return WORDS.get(scene, USUAL_WORDS)


SCENE_HITS = {
    'wobbly-tower': [
        (300, 'Blue lands'), (560, 'Orange lands'), (820, 'Yellow lands'), (1200, 'White lands'),
        (1398, 'White at the right end of the wobble'), (1634, 'White at the left end'),
        (1817, 'White at the right end again'), (1984, 'The tower tips'),
        (2240, 'Blue hits the floor'), (2330, 'Orange hits the floor'),
        (2420, 'Yellow hits the floor'), (2520, 'White hits the floor')],
    'leapfrog': [
        (165, 'White hops'), (290, 'White hops'), (415, 'White hops'), (540, 'White hops'),
        (720, 'Yellow stops'), (810, 'Orange stops'), (900, 'Blue stops'),
        (1200, 'White hops back in'), (1420, 'White on blue'), (1640, 'White on orange'),
        (1860, 'White on yellow'), (2120, 'White lands')],
    'seesaw': [
        (88, 'Orange is half grown'), (300, 'The plank lands'), (620, 'Blue lands on the plank'),
        (840, 'White lands on the plank'), (1060, 'The plank tips'), (1280, 'The plank tips back'),
        (1500, 'Blue jumps up'), (1850, 'Blue slams down'), (1900, 'White flies up'),
        (2380, 'Blue, orange and yellow are in the row'), (2440, 'White lands')],
    'ring-a-ring': [
        (84, 'White is half grown'), (126, 'Orange is half grown'), (170, 'Yellow is half grown'),
        (214, 'Blue is half grown'), (510, 'Skip'), (740, 'Skip'), (970, 'Skip'), (1200, 'Skip'),
        (1430, 'Skip'), (1660, 'The ring stands still'), (1860, 'They let go'),
        (2100, 'Orange falls'), (2140, 'White falls'), (2190, 'Blue falls'),
        (2230, 'Yellow falls')],
    'skipping-rope': [
        (88, 'Blue is half grown'), (163, 'Orange is half grown'), (228, 'Yellow is half grown'),
        (840, 'The rope hits the floor'), (950, 'Orange lands'), (1180, 'The rope hits the floor'),
        (1272, 'Orange lands'), (1468, 'The rope hits the floor'), (1548, 'Orange lands'),
        (1723, 'The rope hits the floor'), (1953, 'The rope trips them'), (2103, 'They bump'),
        (2413, 'Blue lands'), (2433, 'White lands'), (2473, 'Orange lands'),
        (2513, 'Yellow lands')],
    'tug-of-war': [
        (88, 'Blue is half grown'), (141, 'Orange is half grown'), (196, 'Yellow is half grown'),
        (228, 'White is half grown'), (480, 'The team heaves'), (780, 'White heaves'),
        (1080, 'The team heaves'), (1360, 'The team heaves again'), (1560, 'White digs in'),
        (1920, 'The rope flies'), (2300, 'Yellow lands'), (2360, 'White lands'),
        (2370, 'Orange lands'), (2440, 'Blue lands')],
    'swing': [
        (65, 'Orange is half grown'), (185, 'Blue is half grown'), (265, 'Yellow is half grown'),
        (304, 'White is half grown'), (460, 'Blue pushes'), (780, 'Far side, yellow ducks'),
        (1100, 'Blue pushes'), (1420, 'Far side, yellow ducks'), (1760, 'The big push'),
        (1930, 'Yellow ducks'), (2026, 'White is upside down at the top'), (2120, 'Yellow ducks'),
        (2200, 'White flies off'), (2440, 'Blue lands'), (2460, 'Orange lands'),
        (2500, 'Yellow lands'), (2520, 'White lands')],
    'kite': [
        (88, 'Blue is half grown'), (207, 'White is half grown'), (400, 'Step'), (640, 'Step'),
        (880, 'Step'), (1000, 'Blue lifts off'), (1240, 'Orange grabs on'),
        (1520, 'Yellow grabs on'), (2020, 'The string snaps'), (2320, 'Blue lands'),
        (2360, 'Orange lands'), (2400, 'Yellow lands'), (2480, 'White lands')],
}


def hits_of(scene):
    words = words_of(scene)
    up = words + FIRST_LETTER_UP
    return SCENE_HITS[scene] + [
        (words, 'Chips squash to become the word'), (up, 'First letter is half up'),
        (up + 2 * MOTIF_STEP, 'Last letter is half up'),
        (up + 12 * MOTIF_STEP, '"Free" is half down')]


HITS = {scene: hits_of(scene) for scene in SCENES}
