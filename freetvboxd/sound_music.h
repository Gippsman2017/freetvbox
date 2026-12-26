#ifndef FREETVBOX_SOUND_MUSIC_H
#define FREETVBOX_SOUND_MUSIC_H

#include <stdint.h>

#define MUSIC_RATE 48000u
#define MUSIC_TRACKS 4
#define MUSIC_INSTRUMENTS 3
#define MUSIC_ECHO_LIMIT 24000u
#define MUSIC_PAUSE_FADE_FRAMES 96u
#define MUSIC_STOP_FADE_FRAMES 9600u

enum music_track_kind { MUSIC_LEAD, MUSIC_HARMONY, MUSIC_BASS, MUSIC_DRUMS };
enum music_wave { MUSIC_PULSE, MUSIC_TRIANGLE };

struct music_instrument {
  enum music_wave wave;
  double duty;
  double gain;
  double gate;
  uint32_t decay_frames;
  double sustain;
  uint32_t release_frames;
  double soften;
  double vibrato;
};

struct music_drum {
  double gain;
  uint32_t frames;
  double tone_from;
  double tone_to;
  double noise;
  uint32_t period;
  double smoothing;
  int high_pass;
};

struct music_event {
  uint16_t step;
  uint8_t steps;
  uint8_t note;
};

struct music_track {
  const struct music_event *events;
  uint32_t count;
};

struct music_song {
  const char *name;
  uint32_t step_frames;
  uint32_t loop_steps;
  double gain;
  uint32_t echo_frames;
  double echo_send;
  double echo_feedback;
  struct music_instrument instruments[MUSIC_INSTRUMENTS];
  struct music_track tracks[MUSIC_TRACKS];
  const struct music_drum *drums;
  uint32_t drum_count;
};

struct music_voice {
  const struct music_event *event;
  uint32_t at;
  uint32_t length;
  double pitch;
  double phase;
  double lfo_phase;
  double smoothed;
  double sweep;
  double sweep_step;
  uint32_t noise_register;
};

struct sound_music {
  const struct music_song *song;
  int paused;
  int stopping;
  uint32_t frame;
  uint32_t next[MUSIC_TRACKS];
  struct music_voice voices[MUSIC_TRACKS];
  double level;
  double level_step;
  uint32_t echo_slot;
  float echo[MUSIC_ECHO_LIMIT];
};

extern const struct music_song music_songs[];
extern const int music_song_count;

void sound_music_start(struct sound_music *music, const struct music_song *song);
void sound_music_play(struct sound_music *music, const struct music_song *song);
void sound_music_stop(struct sound_music *music);
void sound_music_pause(struct sound_music *music, int paused);
int sound_music_active(const struct sound_music *music);
void sound_music_mix(struct sound_music *music, int32_t *sum, uint32_t frames);
int16_t sound_music_next(struct sound_music *music);

#endif
