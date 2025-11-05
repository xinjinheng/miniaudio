/*
3D spatial audio reflection and diffraction simulation for miniaudio.
Choice of public domain or MIT-0. See license statements at the end of this file.
*/

#ifndef ma_3d_acoustics_h
#define ma_3d_acoustics_h

#include "miniaudio.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Room material types */
typedef enum ma_3d_acoustics_material {
    ma_3d_acoustics_material_unknown = 0,
    ma_3d_acoustics_material_concrete,    /* Hard surface, high reflection */
    ma_3d_acoustics_material_wood,         /* Medium reflection */
    ma_3d_acoustics_material_carpet,       /* Soft surface, low reflection */
    ma_3d_acoustics_material_glass,        /* Hard, reflective surface */
    ma_3d_acoustics_material_curtain,      /* Soft, absorptive */
    ma_3d_acoustics_material_metal,        /* Very hard, reflective */
    ma_3d_acoustics_material_foam,         /* Highly absorptive */
    ma_3d_acoustics_material_count
} ma_3d_acoustics_material;

/* Room configuration */
typedef struct ma_3d_acoustics_room {
    ma_vec3f size;                         /* Width, height, depth */
    ma_3d_acoustics_material materials[6]; /* Left, Right, Front, Back, Floor, Ceiling */
    float air_density;                     /* kg/m³ */
    float sound_speed;                     /* m/s */
} ma_3d_acoustics_room;

/* Obstacle for diffraction */
typedef struct ma_3d_acoustics_obstacle {
    ma_vec3f position;
    ma_vec3f size;
    float absorption_coefficient;          /* 0-1, 0=perfectly reflective, 1=perfectly absorptive */
    float diffraction_coefficient;         /* 0-1, 0=no diffraction, 1=full diffraction */
} ma_3d_acoustics_obstacle;

/* Reflection path */
typedef struct ma_3d_acoustics_reflection_path {
    ma_uint32 order;                       /* Reflection order (1=first reflection, etc.) */
    ma_vec3f reflection_point;             /* Point where reflection occurs */
    float delay;                           /* Delay in seconds */
    float gain;                            /* Gain due to reflection */
    float travel_distance;                 /* Total travel distance */
} ma_3d_acoustics_reflection_path;

/* Diffraction path */
typedef struct ma_3d_acoustics_diffraction_path {
    ma_vec3f diffraction_point;            /* Point where diffraction occurs */
    float delay;                           /* Delay in seconds */
    float gain;                            /* Gain due to diffraction */
    float travel_distance;                 /* Total travel distance */
    float diffraction_angle;               /* Angle of diffraction in radians */
} ma_3d_acoustics_diffraction_path;

/* 3D acoustics configuration */
typedef struct ma_3d_acoustics_config {
    ma_uint32 max_reflections;             /* Maximum number of reflections to simulate */
    ma_uint32 max_diffractions;            /* Maximum number of diffractions to simulate */
    ma_uint32 sample_rate;                 /* Sample rate */
    ma_uint32 channels;                    /* Number of channels */
    ma_format format;                      /* Audio format */
    float ray_tracing_accuracy;            /* Ray tracing accuracy (0-1, higher=more accurate) */
    ma_bool32 enable_reflections;          /* Enable reflections */
    ma_bool32 enable_diffractions;         /* Enable diffractions */
    ma_3d_acoustics_room room;             /* Room configuration */
} ma_3d_acoustics_config;

/* 3D acoustics state */
typedef struct ma_3d_acoustics {
    ma_3d_acoustics_config config;
    ma_uint32 obstacle_count;
    ma_3d_acoustics_obstacle* p_obstacles;
    ma_reflection_path* p_reflection_paths;
    ma_diffraction_path* p_diffraction_paths;
    ma_bool32 is_initialized;
    /* Internal buffers */
    float* p_work_buffer;
    ma_uint32 work_buffer_size;
} ma_3d_acoustics;

/* Node graph integration */
typedef struct ma_3d_acoustics_node_config {
    ma_node_config node_config;\           /* Base node configuration */
    ma_3d_acoustics_config acoustics_config;
} ma_3d_acoustics_node_config;

typedef struct ma_3d_acoustics_node {
    ma_node base_node;
    ma_3d_acoustics acoustics_state;
    /* Source and listener positions */
    ma_vec3f source_position;
    ma_vec3f listener_position;
    ma_vec3f source_velocity;
    ma_vec3f listener_velocity;
} ma_3d_acoustics_node;

/* Initialization functions */
MA_API ma_result ma_3d_acoustics_config_init(ma_3d_acoustics_config* p_config);
MA_API ma_result ma_3d_acoustics_init(const ma_3d_acoustics_config* p_config, ma_3d_acoustics* p_state);
MA_API ma_result ma_3d_acoustics_uninit(ma_3d_acoustics* p_state);

/* Obstacle management */
MA_API ma_result ma_3d_acoustics_add_obstacle(ma_3d_acoustics* p_state, const ma_3d_acoustics_obstacle* p_obstacle);
MA_API ma_result ma_3d_acoustics_remove_obstacle(ma_3d_acoustics* p_state, ma_uint32 index);

/* Acoustics processing */
MA_API ma_result ma_3d_acoustics_process(ma_3d_acoustics* p_state,
                                         void* p_output,
                                         const void* p_input,
                                         ma_uint32 frame_count,
                                         const ma_vec3f* p_source_position,
                                         const ma_vec3f* p_listener_position,
                                         const ma_vec3f* p_source_velocity,
                                         const ma_vec3f* p_listener_velocity);

/* Configuration updates */
MA_API ma_result ma_3d_acoustics_set_room(ma_3d_acoustics* p_state, const ma_3d_acoustics_room* p_room);
MA_API ma_result ma_3d_acoustics_enable_reflections(ma_3d_acoustics* p_state, ma_bool32 enable);
MA_API ma_result ma_3d_acoustics_enable_diffractions(ma_3d_acoustics* p_state, ma_bool32 enable);

/* Node graph functions */
MA_API ma_result ma_3d_acoustics_node_config_init(ma_uint32 channels, ma_uint32 sample_rate, ma_3d_acoustics_node_config* p_config);
MA_API ma_result ma_3d_acoustics_node_init(ma_node_graph* p_node_graph, const ma_3d_acoustics_node_config* p_config, const ma_allocation_callbacks* p_allocation_callbacks, ma_3d_acoustics_node* p_node);
MA_API void ma_3d_acoustics_node_uninit(ma_3d_acoustics_node* p_node, const ma_allocation_callbacks* p_allocation_callbacks);
MA_API ma_result ma_3d_acoustics_node_set_source_position(ma_3d_acoustics_node* p_node, const ma_vec3f* p_position);
MA_API ma_result ma_3d_acoustics_node_set_listener_position(ma_3d_acoustics_node* p_node, const ma_vec3f* p_position);
MA_API ma_result ma_3d_acoustics_node_set_source_velocity(ma_3d_acoustics_node* p_node, const ma_vec3f* p_velocity);
MA_API ma_result ma_3d_acoustics_node_set_listener_velocity(ma_3d_acoustics_node* p_node, const ma_vec3f* p_velocity);

#ifdef __cplusplus
}
#endif

#endif /* ma_3d_acoustics_h */
