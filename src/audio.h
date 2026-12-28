#ifndef KIDNET_AUDIO_H
#define KIDNET_AUDIO_H

#include <stdbool.h>

#include "util.h"

/* Local audio playback backed by the platform player binary
 * (afplay on macOS, paplay/aplay on Linux), executed directly via fork/exec
 * without invoking a shell. */
bool kn_audio_play(const char *file_path, bool enabled, KnError *err);
void kn_audio_stop(void);
bool kn_audio_is_playing(void);

#endif
