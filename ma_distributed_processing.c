/*
Distributed audio processing network for miniaudio.
Choice of public domain or MIT-0. See license statements at the end of this file.
*/

#include "ma_distributed_processing.h"

static void ma_distributed_processing_worker_thread(void* p_user_data)
{
    ma_distributed_processing* p_state = (ma_distributed_processing*)p_user_data;
    ma_network_packet_header header;
    unsigned char payload[MA_NETWORK_MAX_PAYLOAD_SIZE];
    ma_uint32 payload_size;

    while (p_state->is_running) {
        /* Check for incoming packets */
        payload_size = sizeof(payload);
        ma_result result = ma_network_protocol_receive_packet(&p_state->network, &header, payload, &payload_size);
        if (result == MA_SUCCESS) {
            switch (header.packet_type) {
                case MA_NETWORK_PACKET_TYPE_HEARTBEAT:
                    /* Update node status */
                    ma_network_protocol_update_node_status(&p_state->network, header.node_id, 0.0f, 0.0f, 0.0f);
                    break;
                
                case MA_NETWORK_PACKET_TYPE_NODE_DISCOVERY:
                    /* Respond to discovery request */
                    ma_network_protocol_broadcast_heartbeat(&p_state->network);
                    break;
                
                case MA_NETWORK_PACKET_TYPE_TASK_ASSIGNMENT:
                    /* Handle task assignment */
                    // TODO: Implement task execution
                    break;
                
                case MA_NETWORK_PACKET_TYPE_TASK_COMPLETE:
                    /* Handle task completion */
                    ma_network_protocol_complete_task(&p_state->network, header.task_id, header.node_id);
                    break;
                
                case MA_NETWORK_PACKET_TYPE_AUDIO_DATA:
                    /* Handle audio data */
                    // TODO: Implement audio data processing
                    break;
                
                default:
                    break;
            }
        }

        /* Send periodic heartbeat */
        ma_uint64 now = ma_timer_now_ms();
        if (now - p_state->network.last_heartbeat_sent > MA_NETWORK_HEARTBEAT_INTERVAL) {
            ma_network_protocol_broadcast_heartbeat(&p_state->network);
            p_state->network.last_heartbeat_sent = now;
        }

        /* Check node health */
        ma_distributed_processing_check_node_health(p_state);

        /* Balance load */
        ma_distributed_processing_balance_load(p_state);

        /* Sleep for a short time */
        ma_sleep(10);
    }
}

MA_API ma_result ma_distributed_processing_config_init(ma_distributed_processing_config* p_config, ma_uint32 node_id, const char* node_name, const char* ip_address, ma_uint16 port)
{
    if (p_config == NULL || node_name == NULL || ip_address == NULL) {
        return MA_INVALID_ARGS;
    }

    MA_ZERO_OBJECT(p_config);
    
    /* Initialize network configuration */
    ma_network_protocol_config_init(&p_config->network_config, node_id, node_name, ip_address, port);
    
    /* Default values */
    p_config->max_tasks_per_node = 8;
    p_config->load_balance_threshold = 15.0f;
    p_config->fault_tolerance_level = 1;
    p_config->enable_auto_scaling = MA_TRUE;

    return MA_SUCCESS;
}

MA_API ma_result ma_distributed_processing_init(const ma_distributed_processing_config* p_config, ma_distributed_processing* p_state)
{
    if (p_config == NULL || p_state == NULL) {
        return MA_INVALID_ARGS;
    }

    MA_ZERO_OBJECT(p_state);
    p_state->config = *p_config;
    p_state->is_running = MA_TRUE;
    p_state->next_task_id = 1;

    /* Initialize network protocol */
    ma_result result = ma_network_protocol_init(&p_config->network_config, &p_state->network);
    if (result != MA_SUCCESS) {
        return result;
    }

    /* Initialize mutex */
    result = ma_mutex_init(&p_state->mutex, NULL);
    if (result != MA_SUCCESS) {
        ma_network_protocol_uninit(&p_state->network);
        return result;
    }

    /* Initialize worker thread */
    result = ma_thread_create(&p_state->worker_thread, ma_distributed_processing_worker_thread, p_state, NULL);
    if (result != MA_SUCCESS) {
        ma_mutex_uninit(&p_state->mutex);
        ma_network_protocol_uninit(&p_state->network);
        return result;
    }

    /* Discover nodes */
    ma_network_protocol_discover_nodes(&p_state->network);

    return MA_SUCCESS;
}

MA_API ma_result ma_distributed_processing_uninit(ma_distributed_processing* p_state)
{
    if (p_state == NULL) {
        return MA_INVALID_ARGS;
    }

    p_state->is_running = MA_FALSE;

    /* Join worker thread */
    ma_thread_join(&p_state->worker_thread, NULL);

    /* Uninitialize network protocol */
    ma_network_protocol_uninit(&p_state->network);

    /* Uninitialize mutex */
    ma_mutex_uninit(&p_state->mutex);

    /* Free tasks */
    if (p_state->p_tasks != NULL) {
        ma_free(p_state->p_tasks, NULL);
        p_state->p_tasks = NULL;
    }

    return MA_SUCCESS;
}

MA_API ma_result ma_distributed_processing_submit_task(ma_distributed_processing* p_state, ma_distributed_task_type type, ma_distributed_task_priority priority, void* p_data, ma_uint32 data_size, void (*on_complete)(void* p_user_data, ma_result result), void* p_user_data, ma_uint32* p_task_id)
{
    if (p_state == NULL) {
        return MA_INVALID_ARGS;
    }

    ma_mutex_lock(&p_state->mutex);

    /* Allocate tasks if needed */
    if (p_state->p_tasks == NULL) {
        p_state->max_tasks = 64;
        p_state->p_tasks = (ma_distributed_task*)ma_malloc(sizeof(ma_distributed_task) * p_state->max_tasks, NULL);
        if (p_state->p_tasks == NULL) {
            ma_mutex_unlock(&p_state->mutex);
            return MA_OUT_OF_MEMORY;
        }
        MA_ZERO_OBJECT(p_state->p_tasks);
    }

    /* Resize tasks if needed */
    if (p_state->task_count >= p_state->max_tasks) {
        ma_uint32 new_max_tasks = p_state->max_tasks * 2;
        ma_distributed_task* p_new_tasks = (ma_distributed_task*)ma_realloc(p_state->p_tasks, sizeof(ma_distributed_task) * new_max_tasks, NULL);
        if (p_new_tasks == NULL) {
            ma_mutex_unlock(&p_state->mutex);
            return MA_OUT_OF_MEMORY;
        }
        p_state->p_tasks = p_new_tasks;
        p_state->max_tasks = new_max_tasks;
    }

    /* Create new task */
    ma_distributed_task* p_task = &p_state->p_tasks[p_state->task_count];
    p_task->task_id = p_state->next_task_id++;
    p_task->type = type;
    p_task->priority = priority;
    p_task->p_data = p_data;
    p_task->data_size = data_size;
    p_task->deadline = ma_timer_now_ms() + 100; /* 100ms deadline */
    p_task->result = MA_SUCCESS;
    p_task->on_complete = on_complete;
    p_task->p_user_data = p_user_data;

    /* Assign task to node */
    // TODO: Implement intelligent task assignment
    ma_uint32 target_node_id = 0;
    if (p_state->network.node_count > 0) {
        target_node_id = p_state->network.nodes[0].node_id;
    }

    /* Send task assignment */
    ma_network_protocol_assign_task(&p_state->network, p_task->task_id, target_node_id, (ma_uint32)type, (ma_uint32)priority);

    /* Send audio data if needed */
    if (p_data != NULL && data_size > 0) {
        ma_network_protocol_send_audio_data(&p_state->network, p_task->task_id, target_node_id, p_data, 0, data_size);
    }

    p_state->task_count++;

    if (p_task_id != NULL) {
        *p_task_id = p_task->task_id;
    }

    ma_mutex_unlock(&p_state->mutex);

    return MA_SUCCESS;
}

MA_API ma_result ma_distributed_processing_cancel_task(ma_distributed_processing* p_state, ma_uint32 task_id)
{
    if (p_state == NULL) {
        return MA_INVALID_ARGS;
    }

    ma_mutex_lock(&p_state->mutex);

    /* Find task */
    for (ma_uint32 i = 0; i < p_state->task_count; i++) {
        if (p_state->p_tasks[i].task_id == task_id) {
            /* Remove task */
            for (ma_uint32 j = i; j < p_state->task_count - 1; j++) {
                p_state->p_tasks[j] = p_state->p_tasks[j + 1];
            }
            p_state->task_count--;
            break;
        }
    }

    ma_mutex_unlock(&p_state->mutex);

    return MA_SUCCESS;
}

MA_API ma_result ma_distributed_processing_get_task_status(ma_distributed_processing* p_state, ma_uint32 task_id, ma_result* p_result)
{
    if (p_state == NULL || p_result == NULL) {
        return MA_INVALID_ARGS;
    }

    ma_mutex_lock(&p_state->mutex);

    /* Find task */
    for (ma_uint32 i = 0; i < p_state->task_count; i++) {
        if (p_state->p_tasks[i].task_id == task_id) {
            *p_result = p_state->p_tasks[i].result;
            ma_mutex_unlock(&p_state->mutex);
            return MA_SUCCESS;
        }
    }

    ma_mutex_unlock(&p_state->mutex);

    return MA_NOT_FOUND;
}

MA_API ma_result ma_distributed_processing_balance_load(ma_distributed_processing* p_state)
{
    if (p_state == NULL) {
        return MA_INVALID_ARGS;
    }

    /* Simple load balancing: assign tasks to node with least active tasks */
    if (p_state->network.node_count < 2) {
        return MA_SUCCESS;
    }

    ma_mutex_lock(&p_state->mutex);

    /* Calculate average load */
    float total_load = 0.0f;
    for (ma_uint32 i = 0; i < p_state->network.node_count; i++) {
        total_load += p_state->network.nodes[i].active_tasks;
    }
    float avg_load = total_load / p_state->network.node_count;

    /* Find overloaded and underloaded nodes */
    ma_uint32 overloaded_node = MA_INVALID_NODE;
    ma_uint32 underloaded_node = MA_INVALID_NODE;
    float max_load = 0.0f;
    float min_load = (float)MA_UINT32_MAX;

    for (ma_uint32 i = 0; i < p_state->network.node_count; i++) {
        float node_load = p_state->network.nodes[i].active_tasks;
        if (node_load > max_load) {
            max_load = node_load;
            overloaded_node = i;
        }
        if (node_load < min_load) {
            min_load = node_load;
            underloaded_node = i;
        }
    }

    /* Check if load difference exceeds threshold */
    if (max_load - min_load > p_state->config.load_balance_threshold) {
        /* Migrate tasks from overloaded to underloaded node */
        // TODO: Implement task migration
    }

    ma_mutex_unlock(&p_state->mutex);

    return MA_SUCCESS;
}

MA_API ma_result ma_distributed_processing_check_node_health(ma_distributed_processing* p_state)
{
    if (p_state == NULL) {
        return MA_INVALID_ARGS;
    }

    ma_uint64 now = ma_timer_now_ms();

    ma_mutex_lock(&p_state->mutex);

    for (ma_uint32 i = 0; i < p_state->network.node_count; i++) {
        ma_network_node_info* p_node = &p_state->network.nodes[i];
        if (now - p_node->last_heartbeat > MA_NETWORK_NODE_TIMEOUT) {
            /* Node is offline */
            p_node->is_available = MA_FALSE;
            ma_distributed_processing_handle_fault(p_state, p_node->node_id);
        }
    }

    ma_mutex_unlock(&p_state->mutex);

    return MA_SUCCESS;
}

MA_API ma_result ma_distributed_processing_handle_fault(ma_distributed_processing* p_state, ma_uint32 node_id)
{
    if (p_state == NULL) {
        return MA_INVALID_ARGS;
    }

    ma_mutex_lock(&p_state->mutex);

    /* Reassign tasks from failed node */
    for (ma_uint32 i = 0; i < p_state->task_count; i++) {
        ma_distributed_task* p_task = &p_state->p_tasks[i];
        if (!p_task->is_completed) {
            /* Find new node */
            ma_uint32 new_node_id = 0;
            for (ma_uint32 j = 0; j < p_state->network.node_count; j++) {
                if (p_state->network.nodes[j].node_id != node_id && p_state->network.nodes[j].is_available) {
                    new_node_id = p_state->network.nodes[j].node_id;
                    break;
                }
            }

            /* Reassign task */
            if (new_node_id != 0) {
                ma_network_protocol_assign_task(&p_state->network, p_task->task_id, new_node_id, (ma_uint32)p_task->type, (ma_uint32)p_task->priority);
                if (p_task->p_data != NULL && p_task->data_size > 0) {
                    ma_network_protocol_send_audio_data(&p_state->network, p_task->task_id, new_node_id, p_task->p_data, 0, p_task->data_size);
                }
            }
        }
    }

    ma_mutex_unlock(&p_state->mutex);

    return MA_SUCCESS;
}

/* Node graph implementation */
static void ma_distributed_processing_node_process_pcm_frames(ma_node* p_node, const float** ppFramesIn, ma_uint32* pFrameCountIn, float** ppFramesOut, ma_uint32* pFrameCountOut)
{
    ma_distributed_processing_node* p_dp_node = (ma_distributed_processing_node*)p_node;
    ma_distributed_processing* p_state = p_dp_node->p_distributed_state;
    ma_uint32 frame_count = ma_min(*pFrameCountIn, *pFrameCountOut);
    ma_uint32 task_id;

    /* Submit audio processing task */
    ma_result result = ma_distributed_processing_submit_task(
        p_state,
        p_dp_node->task_type,
        p_dp_node->priority,
        (void*)ppFramesIn[0],
        frame_count * ma_get_bytes_per_frame(ma_format_f32, p_node->inputBusCount),
        NULL,
        NULL,
        &task_id);

    if (result != MA_SUCCESS) {
        /* Fallback to local processing if distributed processing fails */
        ma_memcpy(ppFramesOut[0], ppFramesIn[0], frame_count * ma_get_bytes_per_frame(ma_format_f32, p_node->inputBusCount));
        *pFrameCountOut = frame_count;
        return;
    }

    p_dp_node->current_task_id = task_id;

    /* Wait for task completion (non-blocking) */
    // TODO: Implement non-blocking task completion waiting
    
    /* For now, just copy input to output */
    ma_memcpy(ppFramesOut[0], ppFramesIn[0], frame_count * ma_get_bytes_per_frame(ma_format_f32, p_node->inputBusCount));
    *pFrameCountOut = frame_count;
}

MA_API ma_result ma_distributed_processing_node_config_init(ma_distributed_processing_node_config* p_config, ma_distributed_processing* p_distributed_state, ma_distributed_task_type task_type, ma_distributed_task_priority priority)
{
    if (p_config == NULL || p_distributed_state == NULL) {
        return MA_INVALID_ARGS;
    }

    MA_ZERO_OBJECT(p_config);
    p_config->node_config = ma_node_config_init(1, 1, 0);
    p_config->p_distributed_state = p_distributed_state;
    p_config->task_type = task_type;
    p_config->priority = priority;

    return MA_SUCCESS;
}

MA_API ma_result ma_distributed_processing_node_init(ma_node_graph* p_node_graph, const ma_distributed_processing_node_config* p_config, const ma_allocation_callbacks* p_allocation_callbacks, ma_distributed_processing_node* p_node)
{
    if (p_node_graph == NULL || p_config == NULL || p_node == NULL) {
        return MA_INVALID_ARGS;
    }

    MA_ZERO_OBJECT(p_node);

    /* Initialize base node */
    ma_result result = ma_node_init(p_node_graph, &p_config->node_config, p_allocation_callbacks, &p_node->base_node);
    if (result != MA_SUCCESS) {
        return result;
    }

    p_node->base_node.process_pcm_frames = ma_distributed_processing_node_process_pcm_frames;
    p_node->p_distributed_state = p_config->p_distributed_state;
    p_node->task_type = p_config->task_type;
    p_node->priority = p_config->priority;
    p_node->current_task_id = 0;

    return MA_SUCCESS;
}

MA_API void ma_distributed_processing_node_uninit(ma_distributed_processing_node* p_node, const ma_allocation_callbacks* p_allocation_callbacks)
{
    if (p_node == NULL) {
        return;
    }

    ma_node_uninit(&p_node->base_node, p_allocation_callbacks);
}
