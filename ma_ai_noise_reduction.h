/*
AI-based real-time audio noise reduction and enhancement for miniaudio.
Choice of public domain or MIT-0. See license statements at the end of this file.
*/

#ifndef ma_ai_noise_reduction_h
#define ma_ai_noise_reduction_h

#include "miniaudio.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
Noise types that can be detected and reduced.
*/
typedef enum {
    ma_ai_noise_type_unknown = 0,
    ma_ai_noise_type_environmental,
    ma_ai_noise_type_electrical,
    ma_ai_noise_type_voice_interference,
    ma_ai_noise_type_wind,
    ma_ai_noise_type_impulse,
    ma_ai_noise_type_max
} ma_ai_noise_type;

/*
Noise reduction configuration.
*/
typedef struct ma_ai_noise_reduction_config {
    ma_uint32 sample_rate;
    ma_uint32 channels;
    ma_format format;
    ma_uint32 frame_size;
    ma_float32 reduction_strength;
    ma_bool32 enable_auto_detection;
    ma_bool32 enable_enhancement;
} ma_ai_noise_reduction_config;

/*
Noise reduction state.
*/
typedef struct ma_ai_noise_reduction {
    ma_ai_noise_reduction_config config;
    ma_float32* p_work_buffer;
    ma_uint32 work_buffer_size;
    ma_ai_noise_type detected_noise_type;
    ma_float32 noise_floor;
    ma_float32 signal_level;
    ma_float32 snr;
    ma_bool32 is_initialized;
} ma_ai_noise_reduction;

/*
Initialization functions.
*/
MA_API ma_result ma_ai_noise_reduction_config_init(ma_ai_noise_reduction_config* p_config);
MA_API ma_result ma_ai_noise_reduction_init(const ma_ai_noise_reduction_config* p_config, ma_ai_noise_reduction* p_state);
MA_API ma_result ma_ai_noise_reduction_uninit(ma_ai_noise_reduction* p_state);

/*
Processing functions.
*/
MA_API ma_result ma_ai_noise_reduction_process(ma_ai_noise_reduction* p_state, void* p_output, const void* p_input, ma_uint32 frame_count);

/*
Control functions.
*/
MA_API ma_result ma_ai_noise_reduction_set_reduction_strength(ma_ai_noise_reduction* p_state, ma_float32 strength);
MA_API ma_result ma_ai_noise_reduction_get_detected_noise_type(ma_ai_noise_reduction* p_state, ma_ai_noise_type* p_noise_type);
MA_API ma_result ma_ai_noise_reduction_get_snr(ma_ai_noise_reduction* p_state, ma_float32* p_snr);

/*
Node graph integration.
*/
typedef struct ma_ai_noise_reduction_node_config {
    ma_node_config node_config;
    ma_ai_noise_reduction_config nr_config;
} ma_ai_noise_reduction_node_config;

typedef struct ma_ai_noise_reduction_node {
    ma_node base_node;
    ma_ai_noise_reduction nr_state;
} ma_ai_noise_reduction_node;

MA_API ma_result ma_ai_noise_reduction_node_config_init(ma_uint32 channels, ma_uint32 sample_rate, ma_ai_noise_reduction_node_config* p_config);
MA_API ma_result ma_ai_noise_reduction_node_init(ma_node_graph* p_node_graph, const ma_ai_noise_reduction_node_config* p_config, const ma_allocation_callbacks* p_allocation_callbacks, ma_ai_noise_reduction_node* p_node);
MA_API void ma_ai_noise_reduction_node_uninit(ma_ai_noise_reduction_node* p_node, const ma_allocation_callbacks* p_allocation_callbacks);

#ifdef __cplusplus
}
#endif

#endif /* ma_ai_noise_reduction_h */
