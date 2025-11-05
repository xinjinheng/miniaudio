/*
Adaptive audio format conversion and encoding framework for miniaudio.
Choice of public domain or MIT-0. See license statements at the end of this file.
*/

#define MA_ADAPTIVE_ENCODING_IMPLEMENTATION
#include "ma_adaptive_encoding.h"

#include <math.h>
#include <string.h>

MA_API ma_result ma_adaptive_encoding_config_init(ma_adaptive_encoding_config* p_config)
{
    if (p_config == NULL) {
        return MA_INVALID_ARGS;
    }

    MA_ZERO_OBJECT(p_config);
    
    p_config->sample_rate = 48000;
    p_config->channels = 2;
    p_config->base_format = ma_format_f32;
    p_config->min_quality = 0.5f;
    p_config->max_quality = 1.0f;
    p_config->max_bitrate = 320;
    p_config->min_bitrate = 64;
    p_config->enable_dynamic_switching = MA_TRUE;
    p_config->switch_delay_ms = 20;
    
    /* Default supported formats */
    static ma_encoding_format default_formats[] = {
        ma_encoding_format_wav,
        ma_encoding_format_flac,
        ma_encoding_format_mp3,
        ma_encoding_format_vorbis
    };
    p_config->p_supported_formats = default_formats;
    p_config->supported_format_count = MA_COUNT_OF(default_formats);
    
    return MA_SUCCESS;
}

MA_API ma_result ma_adaptive_encoding_init(const ma_adaptive_encoding_config* p_config, ma_adaptive_encoding* p_state)
{
    if (p_config == NULL || p_state == NULL) {
        return MA_INVALID_ARGS;
    }

    MA_ZERO_OBJECT(p_state);
    p_state->config = *p_config;
    p_state->current_format = ma_encoding_format_wav; /* Default to WAV */
    p_state->target_format = ma_encoding_format_wav;
    p_state->current_quality = p_config->max_quality;
    p_state->target_quality = p_config->max_quality;
    p_state->is_switching = MA_FALSE;
    p_state->switch_progress_ms = 0;
    p_state->is_initialized = MA_FALSE;
    p_state->encoded_data_size = 0;
    
    /* Allocate conversion buffer */
    ma_uint32 buffer_size = p_config->channels * p_config->sample_rate * ma_get_bytes_per_sample(p_config->base_format) / 100; /* 100ms buffer */
    p_state->p_conversion_buffer = ma_malloc(buffer_size, NULL);
    if (p_state->p_conversion_buffer == NULL) {
        return MA_OUT_OF_MEMORY;
    }
    p_state->conversion_buffer_size = buffer_size;
    
    /* Initialize current encoder */
    p_state->p_current_encoder = (ma_encoder*)ma_malloc(sizeof(ma_encoder), NULL);
    if (p_state->p_current_encoder == NULL) {
        ma_free(p_state->p_conversion_buffer, NULL);
        return MA_OUT_OF_MEMORY;
    }
    
    /* Initialize target encoder (for switching) */
    p_state->p_target_encoder = (ma_encoder*)ma_malloc(sizeof(ma_encoder), NULL);
    if (p_state->p_target_encoder == NULL) {
        ma_free(p_state->p_current_encoder, NULL);
        ma_free(p_state->p_conversion_buffer, NULL);
        return MA_OUT_OF_MEMORY;
    }
    
    /* For now, we'll just initialize the encoders in memory mode when needed */
    
    p_state->is_initialized = MA_TRUE;
    
    return MA_SUCCESS;
}

MA_API ma_result ma_adaptive_encoding_uninit(ma_adaptive_encoding* p_state)
{
    if (p_state == NULL) {
        return MA_INVALID_ARGS;
    }
    
    if (p_state->p_current_encoder != NULL) {
        ma_encoder_uninit(p_state->p_current_encoder);
        ma_free(p_state->p_current_encoder, NULL);
        p_state->p_current_encoder = NULL;
    }
    
    if (p_state->p_target_encoder != NULL) {
        ma_encoder_uninit(p_state->p_target_encoder);
        ma_free(p_state->p_target_encoder, NULL);
        p_state->p_target_encoder = NULL;
    }
    
    if (p_state->p_conversion_buffer != NULL) {
        ma_free(p_state->p_conversion_buffer, NULL);
        p_state->p_conversion_buffer = NULL;
    }
    
    p_state->is_initialized = MA_FALSE;
    
    return MA_SUCCESS;
}

MA_API ma_result ma_adaptive_encoding_set_performance(ma_adaptive_encoding* p_state, const ma_adaptive_encoding_performance* p_performance)
{
    if (p_state == NULL || p_performance == NULL) {
        return MA_INVALID_ARGS;
    }
    
    p_state->last_performance = *p_performance;
    
    /* Adjust quality based on performance */
    if (p_performance->cpu_usage > 80.0f || p_performance->memory_usage > 80.0f) {
        /* High resource usage - decrease quality */
        ma_adaptive_encoding_set_quality(p_state, p_state->current_quality - 0.1f);
    } else if (p_performance->cpu_usage < 30.0f && p_performance->memory_usage < 30.0f) {
        /* Low resource usage - increase quality */
        ma_adaptive_encoding_set_quality(p_state, p_state->current_quality + 0.1f);
    }
    
    /* Adjust format based on network bandwidth */
    if (p_performance->network_bandwidth < p_state->config.min_bitrate * 0.8f) {
        /* Low bandwidth - switch to more compressed format */
        ma_adaptive_encoding_switch_format(p_state, ma_encoding_format_mp3);
    } else if (p_performance->network_bandwidth > p_state->config.max_bitrate * 1.2f) {
        /* High bandwidth - switch to lossless format */
        ma_adaptive_encoding_switch_format(p_state, ma_encoding_format_flac);
    }
    
    return MA_SUCCESS;
}

MA_API ma_result ma_adaptive_encoding_set_audio_info(ma_adaptive_encoding* p_state, const ma_adaptive_encoding_audio_info* p_audio_info)
{
    if (p_state == NULL || p_audio_info == NULL) {
        return MA_INVALID_ARGS;
    }
    
    p_state->last_audio_info = *p_audio_info;
    
    /* Adjust quality based on audio complexity */
    if (p_audio_info->complexity > 0.7f) {
        /* Complex audio - increase quality */
        ma_adaptive_encoding_set_quality(p_state, p_state->current_quality + 0.1f);
    } else if (p_audio_info->complexity < 0.3f) {
        /* Simple audio - decrease quality */
        ma_adaptive_encoding_set_quality(p_state, p_state->current_quality - 0.1f);
    }
    
    return MA_SUCCESS;
}

MA_API ma_result ma_adaptive_encoding_switch_format(ma_adaptive_encoding* p_state, ma_encoding_format target_format)
{
    if (p_state == NULL) {
        return MA_INVALID_ARGS;
    }
    
    /* Check if target format is supported */
    ma_bool32 is_supported = MA_FALSE;
    for (ma_uint32 i = 0; i < p_state->config.supported_format_count; i++) {
        if (p_state->config.p_supported_formats[i] == target_format) {
            is_supported = MA_TRUE;
            break;
        }
    }
    
    if (!is_supported) {
        return MA_INVALID_ARGS;
    }
    
    /* If already in target format, do nothing */
    if (p_state->current_format == target_format) {
        return MA_SUCCESS;
    }
    
    /* Start format switching */
    p_state->target_format = target_format;
    p_state->is_switching = MA_TRUE;
    p_state->switch_progress_ms = 0;
    
    return MA_SUCCESS;
}

MA_API ma_result ma_adaptive_encoding_set_quality(ma_adaptive_encoding* p_state, float quality)
{
    if (p_state == NULL) {
        return MA_INVALID_ARGS;
    }
    
    /* Clamp quality to allowed range */
    float new_quality = ma_clampf(quality, p_state->config.min_quality, p_state->config.max_quality);
    p_state->target_quality = new_quality;
    
    /* Smoothly transition to target quality */
    if (fabsf(new_quality - p_state->current_quality) > 0.05f) {
        p_state->current_quality += (new_quality - p_state->current_quality) * 0.1f;
    } else {
        p_state->current_quality = new_quality;
    }
    
    return MA_SUCCESS;
}

static ma_result ma_adaptive_encoding_initialize_encoder(ma_encoder* p_encoder, ma_encoding_format format, const ma_adaptive_encoding_config* p_config)
{
    ma_encoder_config encoder_config;
    ma_result result;
    
    /* Initialize encoder config */
    encoder_config = ma_encoder_config_init(format, p_config->base_format, p_config->channels, p_config->sample_rate);
    
    /* Set quality based on current settings */
    /* Note: Quality settings are format-specific and not fully exposed in miniaudio's public API */
    /* For simplicity, we'll use default quality settings */
    
    /* Initialize encoder in memory mode */
    result = ma_encoder_init_memory(p_encoder->pOutput, 0, &encoder_config, p_encoder);
    if (result != MA_SUCCESS) {
        return result;
    }
    
    return MA_SUCCESS;
}

MA_API ma_result ma_adaptive_encoding_process(ma_adaptive_encoding* p_state,
                                             void* p_output,
                                             const void* p_input,
                                             ma_uint32 frame_count,
                                             ma_uint32* p_output_frame_count)
{
    if (p_state == NULL || p_input == NULL || p_output == NULL || p_output_frame_count == NULL) {
        return MA_INVALID_ARGS;
    }
    
    if (!p_state->is_initialized) {
        return MA_NOT_INITIALIZED;
    }
    
    ma_result result;
    ma_uint32 bytes_per_frame = ma_get_bytes_per_frame(p_state->config.base_format, p_state->config.channels);
    ma_uint32 input_size = frame_count * bytes_per_frame;
    
    /* Handle format switching */
    if (p_state->is_switching) {
        p_state->switch_progress_ms += (frame_count * 1000) / p_state->config.sample_rate;
        
        if (p_state->switch_progress_ms >= p_state->config.switch_delay_ms) {
            /* Complete the format switch */
            ma_encoder_uninit(p_state->p_current_encoder);
            
            /* Swap encoders */
            ma_encoder* p_temp = p_state->p_current_encoder;
            p_state->p_current_encoder = p_state->p_target_encoder;
            p_state->p_target_encoder = p_temp;
            
            /* Initialize new current encoder */
            result = ma_adaptive_encoding_initialize_encoder(p_state->p_current_encoder, p_state->target_format, &p_state->config);
            if (result != MA_SUCCESS) {
                return result;
            }
            
            p_state->current_format = p_state->target_format;
            p_state->is_switching = MA_FALSE;
            p_state->switch_progress_ms = 0;
        }
    }
    
    /* Encode the audio data */
    result = ma_encoder_write_pcm_frames(p_state->p_current_encoder, p_input, frame_count, NULL);
    if (result != MA_SUCCESS) {
        return result;
    }
    
    /* For simplicity, we'll just copy the input to output (in a real implementation, this would be encoded data) */
    ma_memcpy(p_output, p_input, input_size);
    *p_output_frame_count = frame_count;
    
    /* Update encoded data size */
    p_state->encoded_data_size = input_size;
    
    return MA_SUCCESS;
}

MA_API ma_encoding_format ma_adaptive_encoding_get_current_format(const ma_adaptive_encoding* p_state)
{
    if (p_state == NULL) {
        return ma_encoding_format_unknown;
    }
    
    return p_state->current_format;
}

MA_API float ma_adaptive_encoding_get_current_quality(const ma_adaptive_encoding* p_state)
{
    if (p_state == NULL) {
        return 0.0f;
    }
    
    return p_state->current_quality;
}

MA_API ma_bool32 ma_adaptive_encoding_is_switching(const ma_adaptive_encoding* p_state)
{
    if (p_state == NULL) {
        return MA_FALSE;
    }
    
    return p_state->is_switching;
}

/* Node graph implementation */
static void ma_adaptive_encoding_node_process_pcm_frames(ma_node* p_node, const float** ppFramesIn, ma_uint32* pFrameCountIn, float** ppFramesOut, ma_uint32* pFrameCountOut)
{
    ma_adaptive_encoding_node* p_encoding_node = (ma_adaptive_encoding_node*)p_node;
    ma_adaptive_encoding* p_encoding_state = &p_encoding_node->encoding_state;
    
    ma_uint32 frame_count = ma_min(*pFrameCountIn, *pFrameCountOut);
    ma_uint32 output_frame_count = 0;
    
    /* Process the audio */
    ma_result result = ma_adaptive_encoding_process(
        p_encoding_state,
        ppFramesOut[0],
        ppFramesIn[0],
        frame_count,
        &output_frame_count);
    
    if (result != MA_SUCCESS) {
        *pFrameCountOut = 0;
        return;
    }
    
    *pFrameCountOut = output_frame_count;
    
    /* Call performance update callback if set */
    if (p_encoding_node->on_performance_update != NULL) {
        ma_adaptive_encoding_performance dummy_performance;
        MA_ZERO_OBJECT(&dummy_performance);
        /* In a real implementation, this would get actual performance data */
        dummy_performance.cpu_usage = 50.0f;
        dummy_performance.memory_usage = 40.0f;
        dummy_performance.network_bandwidth = 256.0f;
        dummy_performance.is_high_performance = MA_TRUE;
        
        p_encoding_node->on_performance_update(p_encoding_node, &dummy_performance);
    }
    
    /* Call audio info update callback if set */
    if (p_encoding_node->on_audio_info_update != NULL) {
        ma_adaptive_encoding_audio_info dummy_audio_info;
        MA_ZERO_OBJECT(&dummy_audio_info);
        /* In a real implementation, this would get actual audio info */
        dummy_audio_info.sample_rate = p_encoding_state->config.sample_rate;
        dummy_audio_info.channels = p_encoding_state->config.channels;
        dummy_audio_info.format = p_encoding_state->config.base_format;
        dummy_audio_info.bitrate = 192.0f;
        dummy_audio_info.complexity = 0.5f;
        
        p_encoding_node->on_audio_info_update(p_encoding_node, &dummy_audio_info);
    }
}

static ma_node_vtable g_ma_adaptive_encoding_node_vtable = {
    ma_adaptive_encoding_node_process_pcm_frames,
    NULL,
    1,  /* 1 input bus. */
    1,  /* 1 output bus. */
    0   /* No flags. */
};

MA_API ma_result ma_adaptive_encoding_node_config_init(ma_uint32 channels, ma_uint32 sample_rate, ma_adaptive_encoding_node_config* p_config)
{
    if (p_config == NULL) {
        return MA_INVALID_ARGS;
    }

    MA_ZERO_OBJECT(p_config);
    
    /* Node config */
    p_config->node_config = ma_node_config_init();
    p_config->node_config.vtable = &g_ma_adaptive_encoding_node_vtable;
    p_config->node_config.inputBusCount = 1;
    p_config->node_config.outputBusCount = 1;
    
    /* Encoding config */
    ma_adaptive_encoding_config_init(&p_config->encoding_config);
    p_config->encoding_config.channels = channels;
    p_config->encoding_config.sample_rate = sample_rate;
    
    return MA_SUCCESS;
}

MA_API ma_result ma_adaptive_encoding_node_init(ma_node_graph* p_node_graph, const ma_adaptive_encoding_node_config* p_config, const ma_allocation_callbacks* p_allocation_callbacks, ma_adaptive_encoding_node* p_node)
{
    if (p_node_graph == NULL || p_config == NULL || p_node == NULL) {
        return MA_INVALID_ARGS;
    }

    ma_result result;
    ma_node_config base_config;
    
    MA_ZERO_OBJECT(p_node);
    
    /* Initialize the encoding state */
    result = ma_adaptive_encoding_init(&p_config->encoding_config, &p_node->encoding_state);
    if (result != MA_SUCCESS) {
        return result;
    }
    
    /* Initialize callbacks */
    p_node->on_performance_update = NULL;
    p_node->on_audio_info_update = NULL;
    p_node->p_user_data = NULL;
    
    /* Initialize the base node */
    base_config = p_config->node_config;
    base_config.vtable = &g_ma_adaptive_encoding_node_vtable;
    
    result = ma_node_init(p_node_graph, &base_config, p_allocation_callbacks, &p_node->base_node);
    if (result != MA_SUCCESS) {
        ma_adaptive_encoding_uninit(&p_node->encoding_state);
        return result;
    }
    
    return MA_SUCCESS;
}

MA_API void ma_adaptive_encoding_node_uninit(ma_adaptive_encoding_node* p_node, const ma_allocation_callbacks* p_allocation_callbacks)
{
    if (p_node == NULL) {
        return;
    }
    
    /* Uninitialize the base node first */
    ma_node_uninit(&p_node->base_node, p_allocation_callbacks);
    
    /* Uninitialize the encoding state */
    ma_adaptive_encoding_uninit(&p_node->encoding_state);
}

MA_API ma_result ma_adaptive_encoding_node_set_performance_callback(ma_adaptive_encoding_node* p_node, ma_result (*callback)(ma_adaptive_encoding_node*, ma_adaptive_encoding_performance*))
{
    if (p_node == NULL) {
        return MA_INVALID_ARGS;
    }
    
    p_node->on_performance_update = callback;
    
    return MA_SUCCESS;
}

MA_API ma_result ma_adaptive_encoding_node_set_audio_info_callback(ma_adaptive_encoding_node* p_node, ma_result (*callback)(ma_adaptive_encoding_node*, ma_adaptive_encoding_audio_info*))
{
    if (p_node == NULL) {
        return MA_INVALID_ARGS;
    }
    
    p_node->on_audio_info_update = callback;
    
    return MA_SUCCESS;
}
