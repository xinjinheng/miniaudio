/*
Distributed audio processing network for miniaudio.
Choice of public domain or MIT-0. See license statements at the end of this file.
*/

#ifndef ma_distributed_processing_h
#define ma_distributed_processing_h

#include "miniaudio.h"
#include "ma_network_protocol.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Task types */
typedef enum {
    MA_DISTRIBUTED_TASK_TYPE_DECODE = 0,
    MA_DISTRIBUTED_TASK_TYPE_EFFECT,
    MA_DISTRIBUTED_TASK_TYPE_MIX,
    MA_DISTRIBUTED_TASK_TYPE_ENCODE,
    MA_DISTRIBUTED_TASK_TYPE_OTHER
} ma_distributed_task_type;

/* Task priority */
typedef enum {
    MA_DISTRIBUTED_TASK_PRIORITY_LOW = 0,
    MA_DISTRIBUTED_TASK_PRIORITY_MEDIUM,
    MA_DISTRIBUTED_TASK_PRIORITY_HIGH
} ma_distributed_task_priority;

/* Distributed processing configuration */
typedef struct {
    ma_network_protocol_config network_config;
    ma_uint32 max_tasks_per_node;
    float load_balance_threshold;
    ma_uint32 fault_tolerance_level;
    ma_bool32 enable_auto_scaling;
} ma_distributed_processing_config;

/* Task context */
typedef struct {
    ma_uint32 task_id;
    ma_distributed_task_type type;
    ma_distributed_task_priority priority;
    void* p_data;
    ma_uint32 data_size;
    ma_uint64 deadline;
    ma_result result;
    void (*on_complete)(void* p_user_data, ma_result result);
    void* p_user_data;
} ma_distributed_task;

/* Distributed processing state */
typedef struct {
    ma_distributed_processing_config config;
    ma_network_protocol network;
    ma_distributed_task* p_tasks;
    ma_uint32 task_count;
    ma_uint32 max_tasks;
    ma_mutex mutex;
    ma_thread worker_thread;
    ma_bool32 is_running;
    ma_uint32 next_task_id;
} ma_distributed_processing;

/* API functions */
MA_API ma_result ma_distributed_processing_config_init(ma_distributed_processing_config* p_config, ma_uint32 node_id, const char* node_name, const char* ip_address, ma_uint16 port);
MA_API ma_result ma_distributed_processing_init(const ma_distributed_processing_config* p_config, ma_distributed_processing* p_state);
MA_API ma_result ma_distributed_processing_uninit(ma_distributed_processing* p_state);
MA_API ma_result ma_distributed_processing_submit_task(ma_distributed_processing* p_state, ma_distributed_task_type type, ma_distributed_task_priority priority, void* p_data, ma_uint32 data_size, void (*on_complete)(void* p_user_data, ma_result result), void* p_user_data, ma_uint32* p_task_id);
MA_API ma_result ma_distributed_processing_cancel_task(ma_distributed_processing* p_state, ma_uint32 task_id);
MA_API ma_result ma_distributed_processing_get_task_status(ma_distributed_processing* p_state, ma_uint32 task_id, ma_result* p_result);
MA_API ma_result ma_distributed_processing_balance_load(ma_distributed_processing* p_state);
MA_API ma_result ma_distributed_processing_check_node_health(ma_distributed_processing* p_state);
MA_API ma_result ma_distributed_processing_handle_fault(ma_distributed_processing* p_state, ma_uint32 node_id);

/* Node graph integration */
typedef struct {
    ma_node_config node_config;
    ma_distributed_processing* p_distributed_state;
    ma_distributed_task_type task_type;
    ma_distributed_task_priority priority;
} ma_distributed_processing_node_config;

typedef struct {
    ma_node base_node;
    ma_distributed_processing* p_distributed_state;
    ma_distributed_task_type task_type;
    ma_distributed_task_priority priority;
    ma_uint32 current_task_id;
} ma_distributed_processing_node;

MA_API ma_result ma_distributed_processing_node_config_init(ma_distributed_processing_node_config* p_config, ma_distributed_processing* p_distributed_state, ma_distributed_task_type task_type, ma_distributed_task_priority priority);
MA_API ma_result ma_distributed_processing_node_init(ma_node_graph* p_node_graph, const ma_distributed_processing_node_config* p_config, const ma_allocation_callbacks* p_allocation_callbacks, ma_distributed_processing_node* p_node);
MA_API void ma_distributed_processing_node_uninit(ma_distributed_processing_node* p_node, const ma_allocation_callbacks* p_allocation_callbacks);

#ifdef __cplusplus
}
#endif

#endif /* ma_distributed_processing_h */
