/*
Adaptive audio format conversion and encoding framework for miniaudio.
Choice of public domain or MIT-0. See license statements at the end of this file.
*/

#ifndef ma_adaptive_encoding_h
#define ma_adaptive_encoding_h

#include "miniaudio.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Performance metrics */
typedef struct ma_adaptive_encoding_performance {
    float cpu_usage;                     /* CPU usage percentage (0-100) */
    float memory_usage;                  /* Memory usage percentage (0-100) */
    float network_bandwidth;             /* Network bandwidth in kbps */
    ma_bool32 is_high_performance;       /* Whether device is in high-performance mode */
} ma_adaptive_encoding_performance;

/* Audio characteristics */
typedef struct ma_adaptive_encoding_audio_info {
    ma_uint32 sample_rate;\              /* Sample rate in Hz */
    ma_uint32 channels;\                 /* Number of channels */
    ma_format format;\                   /* Audio format */
    float bitrate;                      /* Current bitrate in kbps */
    float complexity;                   /* Audio complexity (0-1, 0=simple, 1=complex) */
} ma_adaptive_encoding_audio_info;

/* Adaptive encoding configuration */
typedef struct ma_adaptive_encoding_config {
    ma_uint32 sample_rate;\              /* Base sample rate */
    ma_uint32 channels;\                 /* Base channel count */
    ma_format base_format;\              /* Base audio format */
    ma_encoding_format* p_supported_formats;\ /* List of supported encoding formats */
    ma_uint32 supported_format_count;\   /* Number of supported formats */
    float min_quality;                  /* Minimum quality threshold (0-1) */
    float max_quality;                  /* Maximum quality threshold (0-1) */
    ma_uint32 max_bitrate;              /* Maximum bitrate in kbps */
    ma_uint32 min_bitrate;              /* Minimum bitrate in kbps */
    ma_bool32 enable_dynamic_switching; /* Enable dynamic format switching */
    ma_uint32 switch_delay_ms;          /* Maximum allowed switch delay in ms */
} ma_adaptive_encoding_config;

/* Adaptive encoding state */
typedef struct ma_adaptive_encoding {
    ma_adaptive_encoding_config config;
    ma_encoding_format current_format;\  /* Current encoding format */
    ma_encoding_format target_format;\   /* Target encoding format for switching */
    float current_quality;\             /* Current quality level (0-1) */
    float target_quality;\              /* Target quality level */
    ma_bool32 is_switching;\            /* Whether a format switch is in progress */
    ma_uint32 switch_progress_ms;\      /* Progress of current format switch */
    ma_adaptive_encoding_performance last_performance;
    ma_adaptive_encoding_audio_info last_audio_info;
    ma_bool32 is_initialized;
    /* Internal encoders and decoders for format conversion */
    ma_encoder* p_current_encoder;
    ma_encoder* p_target_encoder;
    /* Work buffers */
    void* p_conversion_buffer;
    ma_uint32 conversion_buffer_size;
    ma_uint32 encoded_data_size;  /* Size of encoded data in conversion buffer */
} ma_adaptive_encoding;

/* Node graph integration */
typedef struct ma_adaptive_encoding_node_config {
    ma_node_config node_config;\         /* Base node configuration */
    ma_adaptive_encoding_config encoding_config;
} ma_adaptive_encoding_node_config;

typedef struct ma_adaptive_encoding_node {
    ma_node base_node;
    ma_adaptive_encoding encoding_state;
    /* Performance monitoring callback */
    ma_result (*on_performance_update)(ma_adaptive_encoding_node* p_node, ma_adaptive_encoding_performance* p_performance);
    /* Audio info update callback */
    ma_result (*on_audio_info_update)(ma_adaptive_encoding_node* p_node, ma_adaptive_encoding_audio_info* p_audio_info);
    void* p_user_data;
} ma_adaptive_encoding_node;

/* Initialization functions */
MA_API ma_result ma_adaptive_encoding_config_init(ma_adaptive_encoding_config* p_config);
MA_API ma_result ma_adaptive_encoding_init(const ma_adaptive_encoding_config* p_config, ma_adaptive_encoding* p_state);
MA_API ma_result ma_adaptive_encoding_uninit(ma_adaptive_encoding* p_state);

/* Dynamic control functions */
MA_API ma_result ma_adaptive_encoding_set_performance(ma_adaptive_encoding* p_state, const ma_adaptive_encoding_performance* p_performance);
MA_API ma_result ma_adaptive_encoding_set_audio_info(ma_adaptive_encoding* p_state, const ma_adaptive_encoding_audio_info* p_audio_info);
MA_API ma_result ma_adaptive_encoding_switch_format(ma_adaptive_encoding* p_state, ma_encoding_format target_format);
MA_API ma_result ma_adaptive_encoding_set_quality(ma_adaptive_encoding* p_state, float quality);

/* Processing functions */
MA_API ma_result ma_adaptive_encoding_process(ma_adaptive_encoding* p_state,
                                             void* p_output,
                                             const void* p_input,
                                             ma_uint32 frame_count,
                                             ma_uint32* p_output_frame_count);

/* Query functions */
MA_API ma_encoding_format ma_adaptive_encoding_get_current_format(const ma_adaptive_encoding* p_state);
MA_API float ma_adaptive_encoding_get_current_quality(const ma_adaptive_encoding* p_state);
MA_API ma_bool32 ma_adaptive_encoding_is_switching(const ma_adaptive_encoding* p_state);

/* Node graph functions */
MA_API ma_result ma_adaptive_encoding_node_config_init(ma_uint32 channels, ma_uint32 sample_rate, ma_adaptive_encoding_node_config* p_config);
MA_API ma_result ma_adaptive_encoding_node_init(ma_node_graph* p_node_graph, const ma_adaptive_encoding_node_config* p_config, const ma_allocation_callbacks* p_allocation_callbacks, ma_adaptive_encoding_node* p_node);
MA_API void ma_adaptive_encoding_node_uninit(ma_adaptive_encoding_node* p_node, const ma_allocation_callbacks* p_allocation_callbacks);
MA_API ma_result ma_adaptive_encoding_node_set_performance_callback(ma_adaptive_encoding_node* p_node, ma_result (*callback)(ma_adaptive_encoding_node*, ma_adaptive_encoding_performance*));
MA_API ma_result ma_adaptive_encoding_node_set_audio_info_callback(ma_adaptive_encoding_node* p_node, ma_result (*callback)(ma_adaptive_encoding_node*, ma_adaptive_encoding_audio_info*));

#ifdef __cplusplus
}
#endif

#endif /* ma_adaptive_encoding_h */
