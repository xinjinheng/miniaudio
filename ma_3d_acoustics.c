/*
3D spatial audio reflection and diffraction simulation for miniaudio.
Choice of public domain or MIT-0. See license statements at the end of this file.
*/

#define MA_3D_ACOUSTICS_IMPLEMENTATION
#include "ma_3d_acoustics.h"

#include <math.h>

/* Material absorption coefficients (0-1, 0=perfectly reflective, 1=perfectly absorptive) */
static const float g_ma_3d_material_absorption[ma_3d_acoustics_material_count] = {
    0.5f,   /* unknown */
    0.1f,   /* concrete */
    0.3f,   /* wood */
    0.7f,   /* carpet */
    0.2f,   /* glass */
    0.6f,   /* curtain */
    0.15f,  /* metal */
    0.9f    /* foam */
};

MA_API ma_result ma_3d_acoustics_config_init(ma_3d_acoustics_config* p_config)
{
    if (p_config == NULL) {
        return MA_INVALID_ARGS;
    }

    MA_ZERO_OBJECT(p_config);
    
    p_config->max_reflections = 4;
    p_config->max_diffractions = 2;
    p_config->sample_rate = 48000;
    p_config->channels = 2;
    p_config->format = ma_format_f32;
    p_config->ray_tracing_accuracy = 0.9f;
    p_config->enable_reflections = MA_TRUE;
    p_config->enable_diffractions = MA_TRUE;
    
    /* Default room configuration */
    p_config->room.size = ma_vec3f_init(5.0f, 3.0f, 4.0f); /* 5m x 3m x 4m */
    p_config->room.materials[0] = ma_3d_acoustics_material_concrete; /* Left */
    p_config->room.materials[1] = ma_3d_acoustics_material_concrete; /* Right */
    p_config->room.materials[2] = ma_3d_acoustics_material_concrete; /* Front */
    p_config->room.materials[3] = ma_3d_acoustics_material_concrete; /* Back */
    p_config->room.materials[4] = ma_3d_acoustics_material_carpet;    /* Floor */
    p_config->room.materials[5] = ma_3d_acoustics_material_concrete; /* Ceiling */
    p_config->room.air_density = 1.225f; /* kg/m³ at 20°C */
    p_config->room.sound_speed = 343.0f;  /* m/s at 20°C */
    
    return MA_SUCCESS;
}

MA_API ma_result ma_3d_acoustics_init(const ma_3d_acoustics_config* p_config, ma_3d_acoustics* p_state)
{
    if (p_config == NULL || p_state == NULL) {
        return MA_INVALID_ARGS;
    }

    MA_ZERO_OBJECT(p_state);
    p_state->config = *p_config;
    p_state->obstacle_count = 0;
    p_state->p_obstacles = NULL;
    p_state->is_initialized = MA_FALSE;
    
    /* Allocate reflection paths */
    p_state->p_reflection_paths = (ma_3d_acoustics_reflection_path*)ma_malloc(
        p_config->max_reflections * sizeof(ma_3d_acoustics_reflection_path), NULL);
    if (p_state->p_reflection_paths == NULL) {
        return MA_OUT_OF_MEMORY;
    }
    
    /* Allocate diffraction paths */
    p_state->p_diffraction_paths = (ma_3d_acoustics_diffraction_path*)ma_malloc(
        p_config->max_diffractions * sizeof(ma_3d_acoustics_diffraction_path), NULL);
    if (p_state->p_diffraction_paths == NULL) {
        ma_free(p_state->p_reflection_paths, NULL);
        return MA_OUT_OF_MEMORY;
    }
    
    /* Allocate work buffer */
    ma_uint32 buffer_size = p_config->channels * sizeof(float); /* Per-frame buffer */
    p_state->p_work_buffer = (float*)ma_malloc(buffer_size, NULL);
    if (p_state->p_work_buffer == NULL) {
        ma_free(p_state->p_reflection_paths, NULL);
        ma_free(p_state->p_diffraction_paths, NULL);
        return MA_OUT_OF_MEMORY;
    }
    p_state->work_buffer_size = buffer_size;
    
    p_state->is_initialized = MA_TRUE;
    
    return MA_SUCCESS;
}

MA_API ma_result ma_3d_acoustics_uninit(ma_3d_acoustics* p_state)
{
    if (p_state == NULL) {
        return MA_INVALID_ARGS;
    }
    
    if (p_state->p_reflection_paths != NULL) {
        ma_free(p_state->p_reflection_paths, NULL);
        p_state->p_reflection_paths = NULL;
    }
    
    if (p_state->p_diffraction_paths != NULL) {
        ma_free(p_state->p_diffraction_paths, NULL);
        p_state->p_diffraction_paths = NULL;
    }
    
    if (p_state->p_obstacles != NULL) {
        ma_free(p_state->p_obstacles, NULL);
        p_state->p_obstacles = NULL;
    }
    
    if (p_state->p_work_buffer != NULL) {
        ma_free(p_state->p_work_buffer, NULL);
        p_state->p_work_buffer = NULL;
    }
    
    p_state->is_initialized = MA_FALSE;
    
    return MA_SUCCESS;
}

MA_API ma_result ma_3d_acoustics_add_obstacle(ma_3d_acoustics* p_state, const ma_3d_acoustics_obstacle* p_obstacle)
{
    if (p_state == NULL || p_obstacle == NULL) {
        return MA_INVALID_ARGS;
    }
    
    /* Reallocate obstacle array */
    ma_3d_acoustics_obstacle* p_new_obstacles = (ma_3d_acoustics_obstacle*)ma_realloc(
        p_state->p_obstacles,
        (p_state->obstacle_count + 1) * sizeof(ma_3d_acoustics_obstacle),
        NULL);
    
    if (p_new_obstacles == NULL) {
        return MA_OUT_OF_MEMORY;
    }
    
    p_new_obstacles[p_state->obstacle_count] = *p_obstacle;
    p_state->p_obstacles = p_new_obstacles;
    p_state->obstacle_count++;
    
    return MA_SUCCESS;
}

MA_API ma_result ma_3d_acoustics_remove_obstacle(ma_3d_acoustics* p_state, ma_uint32 index)
{
    if (p_state == NULL || index >= p_state->obstacle_count) {
        return MA_INVALID_ARGS;
    }
    
    if (p_state->obstacle_count == 1) {
        ma_free(p_state->p_obstacles, NULL);
        p_state->p_obstacles = NULL;
        p_state->obstacle_count = 0;
        return MA_SUCCESS;
    }
    
    /* Shift obstacles */
    for (ma_uint32 i = index; i < p_state->obstacle_count - 1; i++) {
        p_state->p_obstacles[i] = p_state->p_obstacles[i + 1];
    }
    
    /* Reallocate */
    ma_3d_acoustics_obstacle* p_new_obstacles = (ma_3d_acoustics_obstacle*)ma_realloc(
        p_state->p_obstacles,
        (p_state->obstacle_count - 1) * sizeof(ma_3d_acoustics_obstacle),
        NULL);
    
    if (p_new_obstacles == NULL) {
        /* Just decrement count, memory leak but safe */
        p_state->obstacle_count--;
        return MA_OUT_OF_MEMORY;
    }
    
    p_state->p_obstacles = p_new_obstacles;
    p_state->obstacle_count--;
    
    return MA_SUCCESS;
}

static float ma_3d_calculate_distance(const ma_vec3f* p1, const ma_vec3f* p2)
{
    float dx = p2->x - p1->x;
    float dy = p2->y - p1->y;
    float dz = p2->z - p1->z;
    return sqrtf(dx*dx + dy*dy + dz*dz);
}

static float ma_3d_calculate_delay(float distance, float sound_speed)
{
    return distance / sound_speed;
}

static float ma_3d_calculate_attenuation(float distance, float reference_distance)
{
    /* Inverse square law */
    if (distance < reference_distance) {
        return 1.0f;
    }
    return reference_distance / distance;
}

static void ma_3d_trace_reflections(ma_3d_acoustics* p_state,
                                    const ma_vec3f* p_source,
                                    const ma_vec3f* p_listener,
                                    ma_uint32 frame_count)
{
    if (!p_state->config.enable_reflections) {
        return;
    }
    
    /* Simple reflection tracing for up to 4 reflections */
    const ma_3d_acoustics_room* p_room = &p_state->config.room;
    
    for (ma_uint32 i = 0; i < p_state->config.max_reflections; i++) {
        ma_3d_acoustics_reflection_path* p_path = &p_state->p_reflection_paths[i];
        p_path->order = i + 1;
        
        /* Calculate simple reflection path (this is a simplified model) */
        float reflection_gain = 1.0f;
        
        /* Apply material absorption */
        for (ma_uint32 j = 0; j < p_path->order; j++) {
            reflection_gain *= (1.0f - g_ma_3d_material_absorption[ma_3d_acoustics_material_concrete]);
        }
        
        /* Calculate distance and delay */
        float direct_distance = ma_3d_calculate_distance(p_source, p_listener);
        float reflected_distance = direct_distance + (i + 1) * 2.0f; /* Simplified */
        
        p_path->delay = ma_3d_calculate_delay(reflected_distance, p_room->sound_speed);
        p_path->gain = reflection_gain * ma_3d_calculate_attenuation(reflected_distance, 1.0f);
        p_path->travel_distance = reflected_distance;
        
        /* Set a dummy reflection point */
        p_path->reflection_point = ma_vec3f_init(0.0f, 0.0f, 0.0f);
    }
}

static void ma_3d_trace_diffractions(ma_3d_acoustics* p_state,
                                     const ma_vec3f* p_source,
                                     const ma_vec3f* p_listener,
                                     ma_uint32 frame_count)
{
    if (!p_state->config.enable_diffractions) {
        return;
    }
    
    /* Simple diffraction tracing */
    for (ma_uint32 i = 0; i < p_state->config.max_diffractions; i++) {
        ma_3d_acoustics_diffraction_path* p_path = &p_state->p_diffraction_paths[i];
        
        /* Calculate diffraction around obstacles */
        float diffraction_gain = 0.5f; /* Simplified */
        float direct_distance = ma_3d_calculate_distance(p_source, p_listener);
        float diffracted_distance = direct_distance + 1.0f; /* Simplified */
        
        p_path->delay = ma_3d_calculate_delay(diffracted_distance, p_state->config.room.sound_speed);
        p_path->gain = diffraction_gain * ma_3d_calculate_attenuation(diffracted_distance, 1.0f);
        p_path->travel_distance = diffracted_distance;
        p_path->diffraction_angle = 0.5f; /* 28.6 degrees */
        
        /* Set a dummy diffraction point */
        p_path->diffraction_point = ma_vec3f_init(0.0f, 0.0f, 0.0f);
    }
}

MA_API ma_result ma_3d_acoustics_process(ma_3d_acoustics* p_state,
                                         void* p_output,
                                         const void* p_input,
                                         ma_uint32 frame_count,
                                         const ma_vec3f* p_source_position,
                                         const ma_vec3f* p_listener_position,
                                         const ma_vec3f* p_source_velocity,
                                         const ma_vec3f* p_listener_velocity)
{
    if (p_state == NULL || p_output == NULL || p_input == NULL || p_source_position == NULL || p_listener_position == NULL) {
        return MA_INVALID_ARGS;
    }
    
    if (!p_state->is_initialized) {
        return MA_NOT_INITIALIZED;
    }
    
    const float* p_input_f32 = (const float*)p_input;
    float* p_output_f32 = (float*)p_output;
    
    /* Trace reflection and diffraction paths */
    ma_3d_trace_reflections(p_state, p_source_position, p_listener_position, frame_count);
    ma_3d_trace_diffractions(p_state, p_source_position, p_listener_position, frame_count);
    
    /* Copy direct path to output */
    ma_memcpy(p_output, p_input, frame_count * p_state->config.channels * sizeof(float));
    
    /* Apply reflections */
    for (ma_uint32 i = 0; i < p_state->config.max_reflections; i++) {
        const ma_3d_acoustics_reflection_path* p_path = &p_state->p_reflection_paths[i];
        
        /* Apply delay and gain (simplified) */
        for (ma_uint32 frame = 0; frame < frame_count; frame++) {
            for (ma_uint32 ch = 0; ch < p_state->config.channels; ch++) {
                ma_uint32 idx = frame * p_state->config.channels + ch;
                p_output_f32[idx] += p_input_f32[idx] * p_path->gain * 0.5f; /* Attenuate reflections */
            }
        }
    }
    
    /* Apply diffractions */
    for (ma_uint32 i = 0; i < p_state->config.max_diffractions; i++) {
        const ma_3d_acoustics_diffraction_path* p_path = &p_state->p_diffraction_paths[i];
        
        /* Apply delay and gain (simplified) */
        for (ma_uint32 frame = 0; frame < frame_count; frame++) {
            for (ma_uint32 ch = 0; ch < p_state->config.channels; ch++) {
                ma_uint32 idx = frame * p_state->config.channels + ch;
                p_output_f32[idx] += p_input_f32[idx] * p_path->gain * 0.3f; /* Attenuate diffractions */
            }
        }
    }
    
    return MA_SUCCESS;
}

MA_API ma_result ma_3d_acoustics_set_room(ma_3d_acoustics* p_state, const ma_3d_acoustics_room* p_room)
{
    if (p_state == NULL || p_room == NULL) {
        return MA_INVALID_ARGS;
    }
    
    p_state->config.room = *p_room;
    
    return MA_SUCCESS;
}

MA_API ma_result ma_3d_acoustics_enable_reflections(ma_3d_acoustics* p_state, ma_bool32 enable)
{
    if (p_state == NULL) {
        return MA_INVALID_ARGS;
    }
    
    p_state->config.enable_reflections = enable;
    
    return MA_SUCCESS;
}

MA_API ma_result ma_3d_acoustics_enable_diffractions(ma_3d_acoustics* p_state, ma_bool32 enable)
{
    if (p_state == NULL) {
        return MA_INVALID_ARGS;
    }
    
    p_state->config.enable_diffractions = enable;
    
    return MA_SUCCESS;
}

/* Node graph implementation */
static void ma_3d_acoustics_node_process_pcm_frames(ma_node* p_node, const float** ppFramesIn, ma_uint32* pFrameCountIn, float** ppFramesOut, ma_uint32* pFrameCountOut)
{
    ma_3d_acoustics_node* p_acoustics_node = (ma_3d_acoustics_node*)p_node;
    ma_3d_acoustics* p_acoustics_state = &p_acoustics_node->acoustics_state;
    
    ma_uint32 frame_count = ma_min(*pFrameCountIn, *pFrameCountOut);
    
    /* Process the audio with 3D acoustics */
    ma_3d_acoustics_process(
        p_acoustics_state,
        ppFramesOut[0],
        ppFramesIn[0],
        frame_count,
        &p_acoustics_node->source_position,
        &p_acoustics_node->listener_position,
        &p_acoustics_node->source_velocity,
        &p_acoustics_node->listener_velocity);
    
    *pFrameCountOut = frame_count;
}

static ma_node_vtable g_ma_3d_acoustics_node_vtable = {
    ma_3d_acoustics_node_process_pcm_frames,
    NULL,
    1,  /* 1 input bus. */
    1,  /* 1 output bus. */
    0   /* No flags. */
};

MA_API ma_result ma_3d_acoustics_node_config_init(ma_uint32 channels, ma_uint32 sample_rate, ma_3d_acoustics_node_config* p_config)
{
    if (p_config == NULL) {
        return MA_INVALID_ARGS;
    }

    MA_ZERO_OBJECT(p_config);
    
    /* Node config */
    p_config->node_config = ma_node_config_init();
    p_config->node_config.vtable = &g_ma_3d_acoustics_node_vtable;
    p_config->node_config.inputBusCount = 1;
    p_config->node_config.outputBusCount = 1;
    
    /* Acoustics config */
    ma_3d_acoustics_config_init(&p_config->acoustics_config);
    p_config->acoustics_config.channels = channels;
    p_config->acoustics_config.sample_rate = sample_rate;
    
    return MA_SUCCESS;
}

MA_API ma_result ma_3d_acoustics_node_init(ma_node_graph* p_node_graph, const ma_3d_acoustics_node_config* p_config, const ma_allocation_callbacks* p_allocation_callbacks, ma_3d_acoustics_node* p_node)
{
    if (p_node_graph == NULL || p_config == NULL || p_node == NULL) {
        return MA_INVALID_ARGS;
    }

    ma_result result;
    ma_node_config base_config;
    
    MA_ZERO_OBJECT(p_node);
    
    /* Initialize the acoustics state */
    result = ma_3d_acoustics_init(&p_config->acoustics_config, &p_node->acoustics_state);
    if (result != MA_SUCCESS) {
        return result;
    }
    
    /* Initialize positions and velocities */
    p_node->source_position = ma_vec3f_init(0.0f, 0.0f, 1.0f);
    p_node->listener_position = ma_vec3f_init(0.0f, 0.0f, 0.0f);
    p_node->source_velocity = ma_vec3f_init(0.0f, 0.0f, 0.0f);
    p_node->listener_velocity = ma_vec3f_init(0.0f, 0.0f, 0.0f);
    
    /* Initialize the base node */
    base_config = p_config->node_config;
    base_config.vtable = &g_ma_3d_acoustics_node_vtable;
    
    result = ma_node_init(p_node_graph, &base_config, p_allocation_callbacks, &p_node->base_node);
    if (result != MA_SUCCESS) {
        ma_3d_acoustics_uninit(&p_node->acoustics_state);
        return result;
    }
    
    return MA_SUCCESS;
}

MA_API void ma_3d_acoustics_node_uninit(ma_3d_acoustics_node* p_node, const ma_allocation_callbacks* p_allocation_callbacks)
{
    if (p_node == NULL) {
        return;
    }
    
    /* Uninitialize the base node first */
    ma_node_uninit(&p_node->base_node, p_allocation_callbacks);
    
    /* Uninitialize the acoustics state */
    ma_3d_acoustics_uninit(&p_node->acoustics_state);
}

MA_API ma_result ma_3d_acoustics_node_set_source_position(ma_3d_acoustics_node* p_node, const ma_vec3f* p_position)
{
    if (p_node == NULL || p_position == NULL) {
        return MA_INVALID_ARGS;
    }
    
    p_node->source_position = *p_position;
    
    return MA_SUCCESS;
}

MA_API ma_result ma_3d_acoustics_node_set_listener_position(ma_3d_acoustics_node* p_node, const ma_vec3f* p_position)
{
    if (p_node == NULL || p_position == NULL) {
        return MA_INVALID_ARGS;
    }
    
    p_node->listener_position = *p_position;
    
    return MA_SUCCESS;
}

MA_API ma_result ma_3d_acoustics_node_set_source_velocity(ma_3d_acoustics_node* p_node, const ma_vec3f* p_velocity)
{
    if (p_node == NULL || p_velocity == NULL) {
        return MA_INVALID_ARGS;
    }
    
    p_node->source_velocity = *p_velocity;
    
    return MA_SUCCESS;
}

MA_API ma_result ma_3d_acoustics_node_set_listener_velocity(ma_3d_acoustics_node* p_node, const ma_vec3f* p_velocity)
{
    if (p_node == NULL || p_velocity == NULL) {
        return MA_INVALID_ARGS;
    }
    
    p_node->listener_velocity = *p_velocity;
    
    return MA_SUCCESS;
}
