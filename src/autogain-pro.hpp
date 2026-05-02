/*
 * AutoGain-Pro for OBS Studio
 * Intelligent Audio Normalization Plugin
 *
 * Copyright (c) 2026 Ramiro Silva
 * Licensed under GPL-3.0
 *
 * Author: RakkoTV (https://github.com/RakkoTV)
 * Version: 1.0.0
 */

#pragma once

#include <obs-module.h>
#include <util/circlebuf.h>
#include <media-io/audio-resampler.h>

#ifdef __cplusplus
extern "C" {
#endif

// Plugin information
#define PLUGIN_NAME "AutoGain-Pro"
#define PLUGIN_VERSION "1.0.0"
#define PLUGIN_AUTHOR "RakkoTV"

// LUFS target levels
#define LUFS_TARGET -16.0  // EBU R128 standard
#define LUFS_MIN -40.0
#define LUFS_MAX -5.0

// Audio settings
#define MAX_AUDIO_CHANNELS 8
#define SAMPLE_RATE 48000
#define BUFFER_SIZE 1024

// Loudness measurement window (seconds)
#define LOUDNESS_WINDOW 3.0
#define LOUDNESS_MIN_WINDOW 0.4

// Gain adjustment limits
#define GAIN_MIN -20.0  // dB
#define GAIN_MAX +20.0  // dB
#define GATTACK_FAST 0.001  // seconds
#define GATTACK_SLOW 0.050  // seconds

// Presets
typedef enum {
    AG_PRESET_GAMING,
    AG_PRESET_IRL,
    AG_PRESET_MUSIC,
    AG_PRESET_PODCAST,
    AG_PRESET_CUSTOM
} ag_preset_t;

// Plugin context
struct ag_data {
    obs_source_t *source;

    // Audio processing
    float *buffer[MAX_AUDIO_CHANNELS];
    size_t buffer_size;
    struct circlebuf loudness_buffer;

    // Current state
    double current_lufs;
    double target_gain;
    double current_gain;
    bool is_active;

    // Settings
    double target_lufs;
    ag_preset_t preset;
    double attack_time;
    double release_time;
    bool enable_visualizer;
    bool enable_compression;
    double compression_ratio;
    double threshold_db;

    // Resampler
    audio_resampler_t *resampler;

    // Mutex for thread safety
    pthread_mutex_t mutex;
};

// Function declarations
extern const char *ag_get_name(void *type_data);
extern void *ag_create(obs_data_t *settings, obs_source_t *source);
extern void ag_destroy(void *data);
extern void ag_update(void *data, obs_data_t *settings);
extern void ag_activate(void *data);
extern void ag_deactivate(void *data);
extern void *ag_video_tick(void *data, float seconds);
extern struct obs_audio_data *ag_filter_audio(void *data, struct obs_audio_data *audio);
extern void ag_video_render(void *data, gs_effect_t *effect);
extern obs_properties_t *ag_properties(void *data);
extern void ag_defaults(obs_data_t *settings);

#ifdef __cplusplus
}
#endif
