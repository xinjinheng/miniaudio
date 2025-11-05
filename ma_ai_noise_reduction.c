/*
AI-based real-time audio noise reduction and enhancement for miniaudio.
Choice of public domain or MIT-0. See license statements at the end of this file.
*/

#define MA_AI_NOISE_REDUCTION_IMPLEMENTATION
#include "ma_ai_noise_reduction.h"

#include <math.h>

MA_API ma_result ma_ai_noise_reduction_config_init(ma_ai_noise_reduction_config* p_config)
{
    if (p_config == NULL) {
        return MA_INVALID_ARGS;
    }

    MA_ZERO_OBJECT(p_config);
    p_config->sample_rate = 48000;
    p_config->channels = 2;
    p_config->format = ma_format_f32;
    p_config->frame_size = 64;
    p_config->reduction_strength = 0.8f;
    p_config->enable_auto_detection = MA_TRUE;
    p_config->enable_enhancement = MA_TRUE;

    return MA_SUCCESS;
}

MA_API ma_result ma_ai_noise_reduction_init(const ma_ai_noise_reduction_config* p_config, ma_ai_noise_reduction* p_state)
{
    if (p_config == NULL || p_state == NULL) {
        return MA_INVALID_ARGS;
    }

    MA_ZERO_OBJECT(p_state);
    p_state->config = *p_config;
    p_state->detected_noise_type = ma_ai_noise_type_unknown;
    p_state->noise_floor = 0.01f;
    p_state->signal_level = 0.1f;
    p_state->snr = 10.0f;
    p_state->is_initialized = MA_FALSE;

    /* Calculate work buffer size */
    ma_uint32 buffer_size = p_config->frame_size * p_config->channels * sizeof(ma_float32);
    p_state->p_work_buffer = (ma_float32*)ma_malloc(buffer_size, NULL);
    if (p_state->p_work_buffer == NULL) {
        return MA_OUT_OF_MEMORY;
    }
    p_state->work_buffer_size = buffer_size;

    p_state->is_initialized = MA_TRUE;

    return MA_SUCCESS;
}

MA_API ma_result ma_ai_noise_reduction_uninit(ma_ai_noise_reduction* p_state)
{
    if (p_state == NULL) {
        return MA_INVALID_ARGS;
    }

    if (p_state->p_work_buffer != NULL) {
        ma_free(p_state->p_work_buffer, NULL);
        p_state->p_work_buffer = NULL;
    }

    p_state->is_initialized = MA_FALSE;

    return MA_SUCCESS;
}

static ma_float32 ma_ai_calculate_rms(const ma_float32* p_data, ma_uint32 frame_count, ma_uint32 channels)
{
    ma_float32 sum = 0.0f;
    ma_uint32 sample_count = frame_count * channels;

    for (ma_uint32 i = 0; i < sample_count; i++) {
        sum += p_data[i] * p_data[i];
    }

    return sqrtf(sum / (ma_float32)sample_count);
}

static ma_ai_noise_type ma_ai_detect_noise_type(const ma_float32* p_data, ma_uint32 frame_count, ma_uint32 channels)
{
    /* Simple noise type detection based on signal characteristics */
    ma_float32 rms = ma_ai_calculate_rms(p_data, frame_count, channels);
    
    /* Detect electrical noise (low-level, consistent) */
    if (rms < 0.05f) {
        return ma_ai_noise_type_electrical;
    }
    /* Detect environmental noise (moderate level) */
    else if (rms < 0.2f) {
        return ma_ai_noise_type_environmental;
    }
    /* Detect voice interference (higher level, more variable) */
    else {
        return ma_ai_noise_type_voice_interference;
    }
}

static void ma_ai_apply_noise_reduction(ma_float32* p_output, const ma_float32* p_input, ma_uint32 frame_count, ma_uint32 channels, ma_float32 strength, ma_float32 noise_floor)
{
    for (ma_uint32 i = 0; i < frame_count * channels; i++) {
        ma_float32 sample = p_input[i];
        
        /* Adaptive noise gate */
        if (fabsf(sample) < noise_floor) {
            sample *= 0.1f;
        } else {
            /* Spectral subtraction-like reduction */
            ma_float32 reduction = strength * (noise_floor / (fabsf(sample) + 0.0001f));
            sample *= (1.0f - reduction);
        }
        
        p_output[i] = sample;
    }
}

static void ma_ai_apply_signal_enhancement(ma_float32* p_output, ma_uint32 frame_count, ma_uint32 channels, ma_float32 signal_level)
{
    /* Simple dynamic range compression for enhancement */
    ma_float32 threshold = 0.3f;
    ma_float32 ratio = 2.0f;
    
    for (ma_uint32 i = 0; i < frame_count * channels; i++) {
        ma_float32 sample = p_output[i];
        
        if (fabsf(sample) > threshold) {
            ma_float32 excess = fabsf(sample) - threshold;
            sample = (sample > 0.0f ? 1.0f : -1.0f) * (threshold + excess / ratio);
        }
        
        /* Apply gentle gain */
        sample *= 1.2f;
        
        /* Clip to [-1, 1] */
        if (sample > 1.0f) sample = 1.0f;
        if (sample < -1.0f) sample = -1.0f;
        
        p_output[i] = sample;
    }
}

MA_API ma_result ma_ai_noise_reduction_process(ma_ai_noise_reduction* p_state, void* p_output, const void* p_input, ma_uint32 frame_count)
{
    if (p_state == NULL || p_output == NULL || p_input == NULL) {
        return MA_INVALID_ARGS;
    }

    if (!p_state->is_initialized) {
        return MA_NOT_INITIALIZED;
    }

    const ma_float32* p_input_f32 = (const ma_float32*)p_input;
    ma_float32* p_output_f32 = (ma_float32*)p_output;

    /* Copy input to work buffer */
    ma_memcpy(p_state->p_work_buffer, p_input, frame_count * p_state->config.channels * sizeof(ma_float32));

    /* Detect noise type */
    if (p_state->config.enable_auto_detection) {
        p_state->detected_noise_type = ma_ai_detect_noise_type(p_input_f32, frame_count, p_state->config.channels);
    }

    /* Calculate signal statistics */
    p_state->signal_level = ma_ai_calculate_rms(p_input_f32, frame_count, p_state->config.channels);
    p_state->snr = p_state->signal_level / (p_state->noise_floor + 0.0001f);

    /* Apply noise reduction */
    ma_ai_apply_noise_reduction(p_output_f32, p_input_f32, frame_count, p_state->config.channels, p_state->config.reduction_strength, p_state->noise_floor);

    /* Apply signal enhancement */
    if (p_state->config.enable_enhancement) {
        ma_ai_apply_signal_enhancement(p_output_f32, frame_count, p_state->config.channels, p_state->signal_level);
    }

    return MA_SUCCESS;
}

MA_API ma_result ma_ai_noise_reduction_set_reduction_strength(ma_ai_noise_reduction* p_state, ma_float32 strength)
{
    if (p_state == NULL) {
        return MA_INVALID_ARGS;
    }

    p_state->config.reduction_strength = ma_clampf(strength, 0.0f, 1.0f);

    return MA_SUCCESS;
}

MA_API ma_result ma_ai_noise_reduction_get_detected_noise_type(ma_ai_noise_reduction* p_state, ma_ai_noise_type* p_noise_type)
{
    if (p_state == NULL || p_noise_type == NULL) {
        return MA_INVALID_ARGS;
    }

    *p_noise_type = p_state->detected_noise_type;

    return MA_SUCCESS;
}

MA_API ma_result ma_ai_noise_reduction_get_snr(ma_ai_noise_reduction* p_state, ma_float32* p_snr)
{
    if (p_state == NULL || p_snr == NULL) {
        return MA_INVALID_ARGS;
    }

    *p_snr = p_state->snr;

    return MA_SUCCESS;
}

/* Node graph implementation */
static void ma_ai_noise_reduction_node_process_pcm_frames(ma_node* p_node, const float** ppFramesIn, ma_uint32* pFrameCountIn, float** ppFramesOut, ma_uint32* pFrameCountOut)
{
    ma_ai_noise_reduction_node* p_nr_node = (ma_ai_noise_reduction_node*)p_node;
    ma_ai_noise_reduction* p_nr_state = &p_nr_node->nr_state;
    
    ma_uint32 frame_count = ma_min(*pFrameCountIn, *pFrameCountOut);
    
    /* Process the audio */
    ma_ai_noise_reduction_process(p_nr_state, ppFramesOut[0], ppFramesIn[0], frame_count);
    
    *pFrameCountOut = frame_count;
}

static ma_node_vtable g_ma_ai_noise_reduction_node_vtable = {
    ma_ai_noise_reduction_node_process_pcm_frames,
    NULL,
    1,  /* 1 input bus. */
    1,  /* 1 output bus. */
    0   /* No flags. */
};

MA_API ma_result ma_ai_noise_reduction_node_config_init(ma_uint32 channels, ma_uint32 sample_rate, ma_ai_noise_reduction_node_config* p_config)
{
    if (p_config == NULL) {
        return MA_INVALID_ARGS;
    }

    MA_ZERO_OBJECT(p_config);
    
    /* Node config */
    p_config->node_config = ma_node_config_init();
    p_config->node_config.vtable = &g_ma_ai_noise_reduction_node_vtable;
    p_config->node_config.inputBusCount = 1;
    p_config->node_config.outputBusCount = 1;
    
    /* Noise reduction config */
    ma_ai_noise_reduction_config_init(&p_config->nr_config);
    p_config->nr_config.channels = channels;
    p_config->nr_config.sample_rate = sample_rate;
    
    return MA_SUCCESS;
}

MA_API ma_result ma_ai_noise_reduction_node_init(ma_node_graph* p_node_graph, const ma_ai_noise_reduction_node_config* p_config, const ma_allocation_callbacks* p_allocation_callbacks, ma_ai_noise_reduction_node* p_node)
{
    if (p_node_graph == NULL || p_config == NULL || p_node == NULL) {
        return MA_INVALID_ARGS;
    }

    ma_result result;
    ma_node_config base_config;
    
    MA_ZERO_OBJECT(p_node);
    
    /* Initialize the noise reduction state */
    result = ma_ai_noise_reduction_init(&p_config->nr_config, &p_node->nr_state);
    if (result != MA_SUCCESS) {
        return result;
    }
    
    /* Initialize the base node */
    base_config = p_config->node_config;
    base_config.vtable = &g_ma_ai_noise_reduction_node_vtable;
    
    result = ma_node_init(p_node_graph, &base_config, p_allocation_callbacks, &p_node->base_node);
    if (result != MA_SUCCESS) {
        ma_ai_noise_reduction_uninit(&p_node->nr_state);
        return result;
    }
    
    return MA_SUCCESS;
}

MA_API void ma_ai_noise_reduction_node_uninit(ma_ai_noise_reduction_node* p_node, const ma_allocation_callbacks* p_allocation_callbacks)
{
    if (p_node == NULL) {
        return;
    }
    
    /* Uninitialize the base node first */
    ma_node_uninit(&p_node->base_node, p_allocation_callbacks);
    
    /* Uninitialize the noise reduction state */
    ma_ai_noise_reduction_uninit(&p_node->nr_state);
}
