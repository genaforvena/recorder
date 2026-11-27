#ifndef REC_AUDIO_H
#define REC_AUDIO_H
#include <stdint.h>
int audio_list(void);
int audio_start(const char *a, const char *b, const char *out, float ga, float gb);
void audio_stop(void);
unsigned audio_read(int track, int16_t *dst, unsigned frames);
unsigned audio_peak(int track);
unsigned audio_dropped(int track);
unsigned audio_underruns(int track);
unsigned audio_rate(int track);
unsigned audio_channels(int track);
#endif
