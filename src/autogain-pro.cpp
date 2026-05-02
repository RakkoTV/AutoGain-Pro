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

#include "autogain-pro.hpp"
#include "audio-processor.hpp"
#include "loudness-meter.hpp"

#include <cmath>
#include <algorithm>
#include <cstring>

// Localization strings
static const char *ag_strings[] = {
    // English
    "AutoGain-Pro",
    "Intelligent audio normalization with LUFS targeting",
    "Target LUFS",
    "Preset",
    "Gaming",
    "IRL Streaming",
    "Music Production",
    "Podcast",
    "Custom",
    "Attack Time (ms)",
    "Release Time (ms)",
    "Enable Visualizer",
    "Enable Compression",
    "Compression Ratio",
    "Threshold (dB)",
    // Spanish
    "AutoGain-Pro",
    "Normalización inteligente de audio con objetivo LUFS",
    "LUFS Objetivo",
    "Preset",
    "Gaming",
    "Streaming IRL",
    "Producción Musical",
    "Podcast",
    "Personalizado",
    "Tiempo de Ataque (ms)",
    "Tiempo de Liberación (ms)",
    "Habilitar Visualizador",
    "Habilitar Compresión",
    "Ratio de Compresión",
    "Umbral (dB)",
    // Japanese
    "AutoGain-Pro",
    "LUFSターゲティングによるインテリジェントオーディオ正規化",
    "LUFSターゲット",
    "プリセット",
    "ゲーム",
    "IRLストリーミング",
    "音楽制作",
    "ポッドキャスト",
    "カスタム",
    "アタック時間 (ms)",
    "リリース時間 (ms)",
    "ビジュアライザーを有効化",
    "圧縮を有効化",
    "圧縮比",
    "しきい値 (dB)",
    // Chinese
    "AutoGain-Pro",
    "LUFS目标智能音频规范化",
    "LUFS目标",
    "预设",
    "游戏",
    "IRL直播",
    "音乐制作",
    "播客",
    "自定义",
    "起音时间 (ms)",
    "释放时间 (ms)",
    "启用可视化",
    "启用压缩",
    "压缩比",
    "阈值 (dB)",
    nullptr
};


// Preset configurations
struct preset_config {
    double target_lufs;
    double attack_ms;
    double release_ms;
    double compression_ratio;
};

static const preset_config presets[] = {
    [AG_PRESET_GAMING]   = {-14.0, 10.0, 200.0, 2.0},
    [AG_PRESET_IRL]      = {-16.0, 50.0, 500.0, 3.0},
    [AG_PRESET_MUSIC]    = {-10.0, 5.0, 100.0, 4.0},
    [AG_PRESET_PODCAST]  = {-16.0, 100.0, 500.0, 2.5},
};


// Helper functions
static inline double db_to_lin(double db)
{
    return pow(10.0, db / 20.0);
}

static inline double lin_to_db(double lin)
{
    return 20.0 * log10(lin);
}

static inline double clamp(double val, double min_val, double max_val)
{
    return std::max(min_val, std::min(max_val, val));
}


// Plugin implementation
const char *ag_get_name(void *type_data)
{
    UNUSED_PARAMETER(type_data);
    return obs_module_text("AutoGain-Pro");
}


void *ag_create(obs_data_t *settings, obs_source_t *source)
{
    struct ag_data *data = new ag_data();
    data->source = source;

    // Initialize buffers
    for (int i = 0; i < MAX_AUDIO_CHANNELS; i++) {
        data->buffer[i] = new float[BUFFER_SIZE];
        data->buffer_size = BUFFER_SIZE;
    }

    // Initialize circular buffer for loudness history
    circlebuf_reserve(&data->loudness_buffer, sizeof(double) * 480);

    // Initialize mutex
    pthread_mutex_init(&data->mutex, nullptr);

    // Load settings
    ag_update(data, settings);

    blog(LOG_INFO, "[AutoGain-Pro] Plugin created");

    return data;
}


void ag_destroy(void *data)
{
    struct ag_data *ctx = (struct ag_data *)data;

    if (!ctx)
        return;

    pthread_mutex_destroy(&ctx->mutex);

    for (int i = 0; i < MAX_AUDIO_CHANNELS; i++) {
        delete[] ctx->buffer[i];
    }

    circlebuf_free(&ctx->loudness_buffer);

    if (ctx->resampler) {
        audio_resampler_destroy(ctx->resampler);
    }

    delete ctx;

    blog(LOG_INFO, "[AutoGain-Pro] Plugin destroyed");
}


void ag_update(void *data, obs_data_t *settings)
{
    struct ag_data *ctx = (struct ag_data *)data;

    pthread_mutex_lock(&ctx->mutex);

    // Load target LUFS
    ctx->target_lufs = obs_data_get_double(settings, "target_lufs");

    // Load preset
    int preset_idx = obs_data_get_int(settings, "preset");
    ctx->preset = (ag_preset_t)preset_idx;

    // Apply preset if not custom
    if (ctx->preset != AG_PRESET_CUSTOM) {
        const auto &p = presets[ctx->preset];
        ctx->target_lufs = p.target_lufs;
        ctx->attack_time = p.attack_ms / 1000.0;
        ctx->release_time = p.release_ms / 1000.0;
        ctx->compression_ratio = p.compression_ratio;
    } else {
        ctx->attack_time = obs_data_get_double(settings, "attack") / 1000.0;
        ctx->release_time = obs_data_get_double(settings, "release") / 1000.0;
        ctx->compression_ratio = obs_data_get_double(settings, "compression");
    }

    // Load other settings
    ctx->enable_visualizer = obs_data_get_bool(settings, "enable_visualizer");
    ctx->enable_compression = obs_data_get_bool(settings, "enable_compression");
    ctx->threshold_db = obs_data_get_double(settings, "threshold");

    pthread_mutex_unlock(&ctx->mutex);
}


void ag_activate(void *data)
{
    struct ag_data *ctx = (struct ag_data *)data;
    pthread_mutex_lock(&ctx->mutex);
    ctx->is_active = true;
    pthread_mutex_unlock(&ctx->mutex);

    blog(LOG_INFO, "[AutoGain-Pro] Activated");
}


void ag_deactivate(void *data)
{
    struct ag_data *ctx = (struct ag_data *)data;
    pthread_mutex_lock(&ctx->mutex);
    ctx->is_active = false;
    pthread_mutex_unlock(&ctx->mutex);

    blog(LOG_INFO, "[AutoGain-Pro] Deactivated");
}


obs_audio_data *ag_filter_audio(void *data, struct obs_audio_data *audio)
{
    struct ag_data *ctx = (struct ag_data *)data;

    if (!ctx->is_active)
        return audio;

    pthread_mutex_lock(&ctx->mutex);

    // Process each channel
    uint32_t frames = audio->frames;
    float **outputs = new float *[audio->info.speakers];

    for (size_t i = 0; i < audio->info.speakers; i++) {
        outputs[i] = (float *)audio->data[i];

        // Calculate current loudness for this channel
        double channel_lufs = calculate_lufs(outputs[i], frames,
                                              audio->info.samples_per_sec);

        // Add to loudness buffer
        circlebuf_push_back(&ctx->loudness_buffer, &channel_lufs,
                            sizeof(double));

        // Calculate average loudness over window
        double avg_lufs = 0.0;
        size_t samples = ctx->loudness_buffer.size / sizeof(double);
        if (samples > 0) {
            double *values = (double *)ctx->loudness_buffer.data;
            for (size_t j = 0; j < samples; j++) {
                avg_lufs += values[j];
            }
            avg_lufs /= (double)samples;
        }

        ctx->current_lufs = avg_lufs;

        // Calculate required gain adjustment
        double gain_diff = ctx->target_lufs - avg_lufs;

        // Apply smoothing (attack/release)
        double time_constant = (gain_diff > ctx->current_gain) ?
                              ctx->attack_time : ctx->release_time;

        double alpha = 1.0 - exp(-1.0 / (time_constant * audio->info.samples_per_sec));
        ctx->target_gain = gain_diff;
        ctx->current_gain += alpha * (ctx->target_gain - ctx->current_gain);

        // Clamp gain
        ctx->current_gain = clamp(ctx->current_gain, GAIN_MIN, GAIN_MAX);

        // Apply gain to samples
        double gain_linear = db_to_lin(ctx->current_gain);

        // Apply compression if enabled
        if (ctx->enable_compression) {
            for (uint32_t j = 0; j < frames; j++) {
                double sample = (double)outputs[i][j];

                // Apply soft knee compression
                double input_db = lin_to_db(fabs(sample) + 1e-10);

                if (input_db > ctx->threshold_db) {
                    double excess = input_db - ctx->threshold_db;
                    double compressed = ctx->threshold_db + (excess / ctx->compression_ratio);
                    double makeup = compressed - input_db;
                    gain_linear *= db_to_lin(makeup);
                }

                outputs[i][j] = (float)(sample * gain_linear);
            }
        } else {
            for (uint32_t j = 0; j < frames; j++) {
                outputs[i][j] = (float)(outputs[i][j] * gain_linear);
            }
        }
    }

    pthread_mutex_unlock(&ctx->mutex);

    delete[] outputs;
    return audio;
}


obs_properties_t *ag_properties(void *data)
{
    UNUSED_PARAMETER(data);

    obs_properties_t *props = obs_properties_create();

    // Preset selection
    obs_property_t *preset = obs_properties_add_list(props, "preset",
                                    obs_module_text("Preset"),
                                    OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(preset, obs_module_text("Gaming"), AG_PRESET_GAMING);
    obs_property_list_add_int(preset, obs_module_text("IRL Streaming"), AG_PRESET_IRL);
    obs_property_list_add_int(preset, obs_module_text("Music Production"), AG_PRESET_MUSIC);
    obs_property_list_add_int(preset, obs_module_text("Podcast"), AG_PRESET_PODCAST);
    obs_property_list_add_int(preset, obs_module_text("Custom"), AG_PRESET_CUSTOM);

    // Target LUFS
    obs_properties_add_float_slider(props, "target_lufs",
                                    obs_module_text("Target LUFS"),
                                    LUFS_MIN, LUFS_MAX, 0.5);

    // Attack time
    obs_properties_add_float_slider(props, "attack",
                                    obs_module_text("Attack Time (ms)"),
                                    1.0, 200.0, 1.0);

    // Release time
    obs_properties_add_float_slider(props, "release",
                                    obs_module_text("Release Time (ms)"),
                                    10.0, 2000.0, 10.0);

    // Compression
    obs_properties_add_bool(props, "enable_compression",
                            obs_module_text("Enable Compression"));

    obs_properties_add_float_slider(props, "compression",
                                    obs_module_text("Compression Ratio"),
                                    1.0, 20.0, 0.5);

    obs_properties_add_float_slider(props, "threshold",
                                    obs_module_text("Threshold (dB)"),
                                    -60.0, 0.0, 1.0);

    // Visualizer
    obs_properties_add_bool(props, "enable_visualizer",
                            obs_module_text("Enable Visualizer"));

    return props;
}


void ag_defaults(obs_data_t *settings)
{
    obs_data_set_default_double(settings, "target_lufs", LUFS_TARGET);
    obs_data_set_default_int(settings, "preset", AG_PRESET_GAMING);
    obs_data_set_default_double(settings, "attack", 10.0);
    obs_data_set_default_double(settings, "release", 200.0);
    obs_data_set_default_bool(settings, "enable_compression", false);
    obs_data_set_default_double(settings, "compression", 2.0);
    obs_data_set_default_double(settings, "threshold", -20.0);
    obs_data_set_default_bool(settings, "enable_visualizer", true);
}


// Module entry point
void ag_register()
{
    struct obs_source_info info = {};
    info.id = "autogain_pro_filter";
    info.type = OBS_SOURCE_TYPE_FILTER;
    info.output_flags = OBS_SOURCE_AUDIO;
    info.get_name = ag_get_name;
    info.create = ag_create;
    info.destroy = ag_destroy;
    info.update = ag_update;
    info.activate = ag_activate;
    info.deactivate = ag_deactivate;
    info.filter_audio = ag_filter_audio;
    info.get_properties = ag_properties;
    info.get_defaults = ag_defaults;

    obs_register_source(&info);

    blog(LOG_INFO, "[AutoGain-Pro] Plugin registered");
}


bool obs_module_load(void)
{
    obs_register_module(&ag_module);
    ag_register();
    return true;
}


void obs_module_unload(void)
{
    blog(LOG_INFO, "[AutoGain-Pro] Module unloaded");
}


const char *obs_module_name(void)
{
    return "AutoGain-Pro";
}


const char *obs_module_description(void)
{
    return obs_module_text("Intelligent audio normalization with LUFS targeting");
}


OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE(PLUGIN_NAME, "en-US")
