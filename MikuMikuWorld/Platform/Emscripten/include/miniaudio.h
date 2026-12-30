#pragma once
// Minimal miniaudio stand-in for the single-threaded Emscripten build.
// Audio output is disabled in the web build. This header only provides the types and
// no-op calls that Sound.h needs so the rest of the editor still compiles.
#include <stdint.h>

typedef uint32_t ma_uint32;
typedef uint64_t ma_uint64;
typedef int32_t ma_result;

typedef enum ma_format
{
	ma_format_unknown = 0,
	ma_format_s16 = 1
} ma_format;

typedef struct ma_engine { int unused; } ma_engine;
typedef struct ma_sound_group { int unused; } ma_sound_group;
typedef struct ma_audio_buffer { int unused; } ma_audio_buffer;

typedef struct ma_sound
{
	int unused;
	struct
	{
		ma_engine* pEngine;
	} engineNode;
} ma_sound;

#define MA_SOUND_FLAG_NO_PITCH        0x00000001u
#define MA_SOUND_FLAG_NO_SPATIALIZATION 0x00000002u
#define MA_SOUND_FLAG_DECODE          0x00000004u
#define MA_SOUND_FLAG_ASYNC           0x00000008u

static inline ma_result ma_sound_start(ma_sound*) { return 0; }
static inline ma_result ma_sound_stop(ma_sound*) { return 0; }
static inline ma_result ma_sound_seek_to_pcm_frame(ma_sound*, ma_uint64) { return 0; }
static inline int ma_sound_is_playing(const ma_sound*) { return 0; }
static inline ma_result ma_sound_at_end(const ma_sound*) { return 1; }
static inline ma_result ma_sound_get_cursor_in_pcm_frames(const ma_sound*, ma_uint64* cursor) { if (cursor) *cursor = 0; return 0; }
static inline ma_result ma_sound_get_length_in_pcm_frames(const ma_sound*, ma_uint64* length) { if (length) *length = 0; return 0; }
static inline ma_result ma_sound_get_cursor_in_seconds(const ma_sound*, float* cursor) { if (cursor) *cursor = 0.0f; return 0; }
static inline ma_result ma_sound_get_length_in_seconds(const ma_sound*, float* length) { if (length) *length = 0.0f; return 0; }
static inline ma_result ma_sound_set_stop_time_in_milliseconds(ma_sound*, ma_uint64) { return 0; }
static inline ma_uint64 ma_engine_get_time_in_milliseconds(const ma_engine*) { return 0; }
