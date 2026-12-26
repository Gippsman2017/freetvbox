#include <math.h>
#include <string.h>
#include "sound_music.h"

#define ATTACK_FRAMES 96u
#define DRUM_ATTACK_FRAMES 48u
#define VIBRATO_START_FRAMES 5760u
#define VIBRATO_HZ 5.5

static double next_frame_value(struct sound_music *music);
static void advance_position(struct sound_music *music);
static void start_due_events(struct sound_music *music);
static void start_voice(const struct music_song *song, int track, struct music_voice *voice,
  const struct music_event *event);
static double voice_value(const struct music_song *song, int track, struct music_voice *voice);
static double note_value(const struct music_instrument *instrument, struct music_voice *voice);
static double drum_value(const struct music_drum *drum, struct music_voice *voice);
static double envelope(const struct music_instrument *instrument, uint32_t index, uint32_t count);
static double echoed(struct sound_music *music, double dry, double send);
static void move_level(struct sound_music *music);
static uint32_t step_register(uint32_t value);
static double triangle(double phase);
static double wrapped(double phase);
static int16_t clamp_sample(double value);

void sound_music_start(struct sound_music *music, const struct music_song *song) {
  memset(music, 0, sizeof *music);
  if (!song || song->echo_frames > MUSIC_ECHO_LIMIT || !song->step_frames) return;
  music->song = song;
  music->level = 1.0;
}

void sound_music_play(struct sound_music *music, const struct music_song *song) {
  const int same_song_playing = song && music->song == song && !music->stopping;
  if (!same_song_playing) sound_music_start(music, song);
}

void sound_music_stop(struct sound_music *music) {
  if (!music->song) return;
  if (music->paused && music->level <= 0.0) {
    music->song = NULL;
    return;
  }
  music->stopping = 1;
  music->level_step = -1.0 / MUSIC_STOP_FADE_FRAMES;
}

void sound_music_pause(struct sound_music *music, int paused) {
  if (!music->song || music->stopping) return;
  music->paused = paused != 0;
  music->level_step = (paused ? -1.0 : 1.0) / MUSIC_PAUSE_FADE_FRAMES;
}

int sound_music_active(const struct sound_music *music) {
  return music->song && !(music->paused && music->level <= 0.0);
}

void sound_music_mix(struct sound_music *music, int32_t *sum, uint32_t frames) {
  for (uint32_t i = 0; i < frames && music->song; i++) {
    const int16_t value = sound_music_next(music);
    sum[i * 2] += value;
    sum[i * 2 + 1] += value;
  }
}

int16_t sound_music_next(struct sound_music *music) {
  if (!sound_music_active(music)) return 0;
  const double value = next_frame_value(music) * music->level;
  move_level(music);
  return clamp_sample(value);
}

static double next_frame_value(struct sound_music *music) {
  const struct music_song *song = music->song;
  start_due_events(music);
  double dry = 0.0;
  double send = 0.0;
  for (int track = 0; track < MUSIC_TRACKS; track++) {
    const double value = voice_value(song, track, &music->voices[track]);
    dry += value;
    if (track == MUSIC_LEAD || track == MUSIC_HARMONY) send += value;
  }
  const double mixed = echoed(music, dry, send) * song->gain;
  advance_position(music);
  return mixed;
}

static void start_due_events(struct sound_music *music) {
  const struct music_song *song = music->song;
  for (int track = 0; track < MUSIC_TRACKS; track++) {
    const struct music_track *events = &song->tracks[track];
    if (music->next[track] >= events->count) continue;
    const struct music_event *event = &events->events[music->next[track]];
    if ((uint32_t)event->step * song->step_frames != music->frame) continue;
    start_voice(song, track, &music->voices[track], event);
    music->next[track]++;
  }
}

static void advance_position(struct sound_music *music) {
  const struct music_song *song = music->song;
  if (song->echo_frames) music->echo_slot = (music->echo_slot + 1) % song->echo_frames;
  if (++music->frame < song->loop_steps * song->step_frames) return;
  music->frame = 0;
  memset(music->next, 0, sizeof music->next);
}

static void start_voice(const struct music_song *song, int track, struct music_voice *voice,
  const struct music_event *event) {
  memset(voice, 0, sizeof *voice);
  voice->event = event;
  const uint32_t slot = (uint32_t)event->steps * song->step_frames;
  voice->noise_register = 1;
  if (track == MUSIC_DRUMS) {
    if (event->note >= song->drum_count) return;
    const struct music_drum *drum = &song->drums[event->note];
    voice->length = drum->frames < slot ? drum->frames : slot;
    voice->sweep = drum->tone_from;
    if (drum->tone_from > 0.0 && voice->length) {
      voice->sweep_step = pow(drum->tone_to / drum->tone_from, 1.0 / voice->length);
    }
    return;
  }
  voice->length = (uint32_t)floor(slot * song->instruments[track].gate);
  voice->pitch = 440.0 * pow(2.0, (event->note - 69) / 12.0);
}

static double voice_value(const struct music_song *song, int track, struct music_voice *voice) {
  if (!voice->event || voice->at >= voice->length) return 0.0;
  const double value = track == MUSIC_DRUMS
    ? drum_value(&song->drums[voice->event->note], voice)
    : note_value(&song->instruments[track], voice);
  voice->at++;
  return value;
}

static double note_value(const struct music_instrument *instrument, struct music_voice *voice) {
  const uint32_t index = voice->at;
  const double wobble = index < VIBRATO_START_FRAMES
    ? 0.0
    : instrument->vibrato * triangle(voice->lfo_phase);
  voice->lfo_phase = wrapped(voice->lfo_phase + VIBRATO_HZ / MUSIC_RATE);
  voice->phase = wrapped(voice->phase + voice->pitch * (1.0 + wobble) / MUSIC_RATE);
  const double raw = instrument->wave == MUSIC_PULSE
    ? (voice->phase < instrument->duty ? 1.0 : -1.0)
    : triangle(voice->phase);
  voice->smoothed += instrument->soften * (raw - voice->smoothed);
  return voice->smoothed * instrument->gain * envelope(instrument, index, voice->length);
}

static double drum_value(const struct music_drum *drum, struct music_voice *voice) {
  const uint32_t index = voice->at;
  const uint32_t period = drum->period ? drum->period : 1;
  if (drum->noise > 0.0 && index % period == 0) {
    voice->noise_register = step_register(voice->noise_register);
  }
  const double noise = voice->noise_register & 1 ? 1.0 : -1.0;
  voice->smoothed += drum->smoothing * (noise - voice->smoothed);
  const double shaped = drum->high_pass ? noise - voice->smoothed : voice->smoothed;
  const double left = 1.0 - (double)index / voice->length;
  double tone = 0.0;
  if (drum->tone_from > 0.0) {
    voice->phase = wrapped(voice->phase + voice->sweep / MUSIC_RATE);
    voice->sweep *= voice->sweep_step;
    tone = triangle(voice->phase);
  }
  const double attack = index < DRUM_ATTACK_FRAMES ? (double)index / DRUM_ATTACK_FRAMES : 1.0;
  return drum->gain * attack * left * left * (tone + drum->noise * shaped);
}

static double envelope(const struct music_instrument *instrument, uint32_t index, uint32_t count) {
  if (count <= ATTACK_FRAMES) return 0.0;
  const uint32_t release_limit = count - ATTACK_FRAMES;
  const uint32_t release = instrument->release_frames < release_limit
    ? instrument->release_frames
    : release_limit;
  const uint32_t release_start = count - release;
  const double decayed = instrument->decay_frames
    ? 1.0 - (1.0 - instrument->sustain) * (index - ATTACK_FRAMES) / instrument->decay_frames
    : instrument->sustain;
  const double level = index < ATTACK_FRAMES
    ? (double)index / ATTACK_FRAMES
    : decayed > instrument->sustain ? decayed : instrument->sustain;
  if (index < release_start || !release) return level;
  return level * (count - index) / release;
}

static double echoed(struct sound_music *music, double dry, double send) {
  const struct music_song *song = music->song;
  if (!song->echo_frames) return dry;
  float *slot = &music->echo[music->echo_slot];
  const double delayed = *slot;
  *slot = (float)(send * song->echo_send + delayed * song->echo_feedback);
  return dry + delayed;
}

static void move_level(struct sound_music *music) {
  if (music->level_step == 0.0) return;
  music->level += music->level_step;
  if (music->level >= 1.0) {
    music->level = 1.0;
    music->level_step = 0.0;
  }
  if (music->level > 0.0) return;
  music->level = 0.0;
  music->level_step = 0.0;
  if (music->stopping) music->song = NULL;
}

static uint32_t step_register(uint32_t value) {
  const uint32_t bit = (value ^ (value >> 1)) & 1u;
  return (value >> 1) | (bit << 14);
}

static double triangle(double phase) {
  const double distance = phase - 0.5;
  return 1.0 - 4.0 * (distance < 0.0 ? -distance : distance);
}

static double wrapped(double phase) {
  return phase >= 1.0 ? phase - 1.0 : phase;
}

static int16_t clamp_sample(double value) {
  const double scaled = value * 32767.0;
  if (scaled >= 32767.0) return INT16_MAX;
  if (scaled <= -32768.0) return INT16_MIN;
  return (int16_t)(scaled >= 0.0 ? scaled + 0.5 : scaled - 0.5);
}
