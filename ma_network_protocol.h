/*
Distributed audio processing network protocol for miniaudio.
Choice of public domain or MIT-0. See license statements at the end of this file.
*/

#ifndef ma_network_protocol_h
#define ma_network_protocol_h

#include "miniaudio.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Protocol constants */
#define MA_NETWORK_PROTOCOL_VERSION 1
#define MA_NETWORK_MAX_NODES 32
#define MA_NETWORK_MAX_TASKS 64
#define MA_NETWORK_PACKET_HEADER_SIZE 24
#define MA_NETWORK_MAX_PAYLOAD_SIZE 4096
#define MA_NETWORK_HEARTBEAT_INTERVAL 500  /* ms */
#define MA_NETWORK_NODE_TIMEOUT 2000       /* ms */

/* Packet types */
typedef enum {
    MA_NETWORK_PACKET_TYPE_HEARTBEAT = 0,
    MA_NETWORK_PACKET_TYPE_NODE_DISCOVERY,
    MA_NETWORK_PACKET_TYPE_NODE_RESPONSE,
    MA_NETWORK_PACKET_TYPE_TASK_ASSIGNMENT,
    MA_NETWORK_PACKET_TYPE_TASK_COMPLETE,
    MA_NETWORK_PACKET_TYPE_AUDIO_DATA,
    MA_NETWORK_PACKET_TYPE_CONTROL,
    MA_NETWORK_PACKET_TYPE_ERROR
} ma_network_packet_type;

/* Node information */
typedef struct {
    ma_uint32 node_id;
    char name[64];
    char ip_address[16];
    ma_uint16 port;
    float cpu_usage;
    float memory_usage;
    float network_bandwidth;
    ma_uint32 active_tasks;
    ma_bool32 is_available;
    ma_uint64 last_heartbeat;
} ma_network_node_info;

/* Task information */
typedef struct {
    ma_uint32 task_id;
    ma_uint32 node_id;
    ma_uint32 type;
    ma_uint32 priority;
    ma_uint64 timestamp;
    ma_bool32 is_completed;
} ma_network_task_info;

/* Audio data packet header */
typedef struct {
    ma_uint32 protocol_version;
    ma_uint32 packet_type;
    ma_uint32 node_id;
    ma_uint32 task_id;
    ma_uint64 timestamp;
    ma_uint32 frame_count;
    ma_uint32 payload_size;
} ma_network_packet_header;

/* Network protocol configuration */
typedef struct {
    ma_uint32 node_id;
    const char* node_name;
    const char* ip_address;
    ma_uint16 port;
    ma_uint32 max_nodes;
    ma_uint32 max_tasks;
} ma_network_protocol_config;

/* Network protocol state */
typedef struct {
    ma_network_protocol_config config;
    ma_socket socket;
    ma_network_node_info nodes[MA_NETWORK_MAX_NODES];
    ma_uint32 node_count;
    ma_network_task_info tasks[MA_NETWORK_MAX_TASKS];
    ma_uint32 task_count;
    ma_uint64 last_heartbeat_sent;
    ma_uint64 last_heartbeat_received;
    ma_bool32 is_running;
} ma_network_protocol;

/* API functions */
MA_API ma_result ma_network_protocol_config_init(ma_network_protocol_config* p_config, ma_uint32 node_id, const char* node_name, const char* ip_address, ma_uint16 port);
MA_API ma_result ma_network_protocol_init(const ma_network_protocol_config* p_config, ma_network_protocol* p_state);
MA_API ma_result ma_network_protocol_uninit(ma_network_protocol* p_state);
MA_API ma_result ma_network_protocol_send_packet(ma_network_protocol* p_state, const ma_network_packet_header* p_header, const void* p_payload);
MA_API ma_result ma_network_protocol_receive_packet(ma_network_protocol* p_state, ma_network_packet_header* p_header, void* p_payload, ma_uint32* p_payload_size);
MA_API ma_result ma_network_protocol_broadcast_heartbeat(ma_network_protocol* p_state);
MA_API ma_result ma_network_protocol_discover_nodes(ma_network_protocol* p_state);
MA_API ma_result ma_network_protocol_update_node_status(ma_network_protocol* p_state, ma_uint32 node_id, float cpu_usage, float memory_usage, float network_bandwidth);
MA_API ma_result ma_network_protocol_assign_task(ma_network_protocol* p_state, ma_uint32 task_id, ma_uint32 node_id, ma_uint32 task_type, ma_uint32 priority);
MA_API ma_result ma_network_protocol_complete_task(ma_network_protocol* p_state, ma_uint32 task_id, ma_uint32 node_id);
MA_API ma_result ma_network_protocol_send_audio_data(ma_network_protocol* p_state, ma_uint32 task_id, ma_uint32 node_id, const void* p_audio_data, ma_uint32 frame_count, ma_uint32 payload_size);

#ifdef __cplusplus
}
#endif

#endif /* ma_network_protocol_h */
