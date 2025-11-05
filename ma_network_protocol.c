/*
Distributed audio processing network protocol for miniaudio.
Choice of public domain or MIT-0. See license statements at the end of this file.
*/

#include "ma_network_protocol.h"

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "ws2_32.lib")
#else
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <unistd.h>
#endif

MA_API ma_result ma_network_protocol_config_init(ma_network_protocol_config* p_config, ma_uint32 node_id, const char* node_name, const char* ip_address, ma_uint16 port)
{
    if (p_config == NULL || node_name == NULL || ip_address == NULL) {
        return MA_INVALID_ARGS;
    }

    MA_ZERO_OBJECT(p_config);
    p_config->node_id = node_id;
    ma_strncpy(p_config->name, node_name, sizeof(p_config->name));
    ma_strncpy(p_config->ip_address, ip_address, sizeof(p_config->ip_address));
    p_config->port = port;
    p_config->max_nodes = MA_NETWORK_MAX_NODES;
    p_config->max_tasks = MA_NETWORK_MAX_TASKS;

    return MA_SUCCESS;
}

MA_API ma_result ma_network_protocol_init(const ma_network_protocol_config* p_config, ma_network_protocol* p_state)
{
    if (p_config == NULL || p_state == NULL) {
        return MA_INVALID_ARGS;
    }

    MA_ZERO_OBJECT(p_state);
    p_state->config = *p_config;
    p_state->is_running = MA_TRUE;

#ifdef _WIN32
    WSADATA wsaData;
    int result = WSAStartup(MAKEWORD(2, 2), &wsaData);
    if (result != 0) {
        return MA_SOCKET_NOT_SUPPORTED;
    }
#endif

    /* Create UDP socket */
    int socket_fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (socket_fd == -1) {
        return MA_SOCKET_NOT_SUPPORTED;
    }

    /* Set socket to non-blocking */
#ifdef _WIN32
    u_long mode = 1;
    ioctlsocket(socket_fd, FIONBIO, &mode);
#else
    int flags = fcntl(socket_fd, F_GETFL, 0);
    fcntl(socket_fd, F_SETFL, flags | O_NONBLOCK);
#endif

    /* Bind socket */
    struct sockaddr_in addr;
    addr.sin_family = AF_INET;
    addr.sin_port = htons(p_config->port);
    addr.sin_addr.s_addr = inet_addr(p_config->ip_address);

    if (bind(socket_fd, (struct sockaddr*)&addr, sizeof(addr)) == -1) {
#ifdef _WIN32
        closesocket(socket_fd);
        WSACleanup();
#else
        close(socket_fd);
#endif
        return MA_SOCKET_NOT_SUPPORTED;
    }

    p_state->socket = (ma_socket)socket_fd;

    return MA_SUCCESS;
}

MA_API ma_result ma_network_protocol_uninit(ma_network_protocol* p_state)
{
    if (p_state == NULL) {
        return MA_INVALID_ARGS;
    }

    if (p_state->socket != 0) {
#ifdef _WIN32
        closesocket((SOCKET)p_state->socket);
        WSACleanup();
#else
        close((int)p_state->socket);
#endif
        p_state->socket = 0;
    }

    p_state->is_running = MA_FALSE;

    return MA_SUCCESS;
}

MA_API ma_result ma_network_protocol_send_packet(ma_network_protocol* p_state, const ma_network_packet_header* p_header, const void* p_payload)
{
    if (p_state == NULL || p_header == NULL) {
        return MA_INVALID_ARGS;
    }

    /* Create buffer for packet */
    unsigned char buffer[MA_NETWORK_PACKET_HEADER_SIZE + MA_NETWORK_MAX_PAYLOAD_SIZE];
    ma_uint32 buffer_size = MA_NETWORK_PACKET_HEADER_SIZE;

    /* Copy header */
    ma_network_packet_header* p_out_header = (ma_network_packet_header*)buffer;
    *p_out_header = *p_header;
    p_out_header->protocol_version = htonl(p_out_header->protocol_version);
    p_out_header->packet_type = htonl(p_out_header->packet_type);
    p_out_header->node_id = htonl(p_out_header->node_id);
    p_out_header->task_id = htonl(p_out_header->task_id);
    p_out_header->timestamp = htonll(p_out_header->timestamp);
    p_out_header->frame_count = htonl(p_out_header->frame_count);
    p_out_header->payload_size = htonl(p_out_header->payload_size);

    /* Copy payload */
    if (p_payload != NULL && p_header->payload_size > 0) {
        if (p_header->payload_size > MA_NETWORK_MAX_PAYLOAD_SIZE) {
            return MA_INVALID_ARGS;
        }
        ma_memcpy(buffer + MA_NETWORK_PACKET_HEADER_SIZE, p_payload, p_header->payload_size);
        buffer_size += p_header->payload_size;
    }

    /* Send to all nodes */
    for (ma_uint32 i = 0; i < p_state->node_count; i++) {
        struct sockaddr_in addr;
        addr.sin_family = AF_INET;
        addr.sin_port = htons(p_state->nodes[i].port);
        addr.sin_addr.s_addr = inet_addr(p_state->nodes[i].ip_address);

        int sent_bytes = sendto((int)p_state->socket, (const char*)buffer, buffer_size, 0, (struct sockaddr*)&addr, sizeof(addr));
        if (sent_bytes == -1) {
            continue; /* Ignore send errors for now */
        }
    }

    return MA_SUCCESS;
}

MA_API ma_result ma_network_protocol_receive_packet(ma_network_protocol* p_state, ma_network_packet_header* p_header, void* p_payload, ma_uint32* p_payload_size)
{
    if (p_state == NULL || p_header == NULL || p_payload_size == NULL) {
        return MA_INVALID_ARGS;
    }

    unsigned char buffer[MA_NETWORK_PACKET_HEADER_SIZE + MA_NETWORK_MAX_PAYLOAD_SIZE];
    struct sockaddr_in addr;
    socklen_t addr_len = sizeof(addr);

    int recv_bytes = recvfrom((int)p_state->socket, (char*)buffer, sizeof(buffer), 0, (struct sockaddr*)&addr, &addr_len);
    if (recv_bytes == -1) {
        return MA_NO_DATA_AVAILABLE;
    }

    if (recv_bytes < MA_NETWORK_PACKET_HEADER_SIZE) {
        return MA_INVALID_DATA;
    }

    /* Parse header */
    ma_network_packet_header* p_in_header = (ma_network_packet_header*)buffer;
    p_header->protocol_version = ntohl(p_in_header->protocol_version);
    p_header->packet_type = ntohl(p_in_header->packet_type);
    p_header->node_id = ntohl(p_in_header->node_id);
    p_header->task_id = ntohl(p_in_header->task_id);
    p_header->timestamp = ntohll(p_in_header->timestamp);
    p_header->frame_count = ntohl(p_in_header->frame_count);
    p_header->payload_size = ntohl(p_in_header->payload_size);

    /* Parse payload */
    if (p_payload != NULL && p_header->payload_size > 0) {
        ma_uint32 actual_payload_size = recv_bytes - MA_NETWORK_PACKET_HEADER_SIZE;
        if (actual_payload_size > *p_payload_size) {
            actual_payload_size = *p_payload_size;
        }
        ma_memcpy(p_payload, buffer + MA_NETWORK_PACKET_HEADER_SIZE, actual_payload_size);
        *p_payload_size = actual_payload_size;
    } else {
        *p_payload_size = 0;
    }

    return MA_SUCCESS;
}

MA_API ma_result ma_network_protocol_broadcast_heartbeat(ma_network_protocol* p_state)
{
    if (p_state == NULL) {
        return MA_INVALID_ARGS;
    }

    ma_network_packet_header header;
    MA_ZERO_OBJECT(&header);
    header.protocol_version = MA_NETWORK_PROTOCOL_VERSION;
    header.packet_type = MA_NETWORK_PACKET_TYPE_HEARTBEAT;
    header.node_id = p_state->config.node_id;
    header.timestamp = ma_timer_now_ms();
    header.payload_size = 0;

    return ma_network_protocol_send_packet(p_state, &header, NULL);
}

MA_API ma_result ma_network_protocol_discover_nodes(ma_network_protocol* p_state)
{
    if (p_state == NULL) {
        return MA_INVALID_ARGS;
    }

    ma_network_packet_header header;
    MA_ZERO_OBJECT(&header);
    header.protocol_version = MA_NETWORK_PROTOCOL_VERSION;
    header.packet_type = MA_NETWORK_PACKET_TYPE_NODE_DISCOVERY;
    header.node_id = p_state->config.node_id;
    header.timestamp = ma_timer_now_ms();
    header.payload_size = 0;

    return ma_network_protocol_send_packet(p_state, &header, NULL);
}

MA_API ma_result ma_network_protocol_update_node_status(ma_network_protocol* p_state, ma_uint32 node_id, float cpu_usage, float memory_usage, float network_bandwidth)
{
    if (p_state == NULL) {
        return MA_INVALID_ARGS;
    }

    /* Find node */
    for (ma_uint32 i = 0; i < p_state->node_count; i++) {
        if (p_state->nodes[i].node_id == node_id) {
            p_state->nodes[i].cpu_usage = cpu_usage;
            p_state->nodes[i].memory_usage = memory_usage;
            p_state->nodes[i].network_bandwidth = network_bandwidth;
            p_state->nodes[i].last_heartbeat = ma_timer_now_ms();
            return MA_SUCCESS;
        }
    }

    /* Add new node if space available */
    if (p_state->node_count < p_state->config.max_nodes) {
        ma_network_node_info* p_node = &p_state->nodes[p_state->node_count];
        p_node->node_id = node_id;
        p_node->cpu_usage = cpu_usage;
        p_node->memory_usage = memory_usage;
        p_node->network_bandwidth = network_bandwidth;
        p_node->last_heartbeat = ma_timer_now_ms();
        p_node->is_available = MA_TRUE;
        p_state->node_count++;
        return MA_SUCCESS;
    }

    return MA_OUT_OF_MEMORY;
}

MA_API ma_result ma_network_protocol_assign_task(ma_network_protocol* p_state, ma_uint32 task_id, ma_uint32 node_id, ma_uint32 task_type, ma_uint32 priority)
{
    if (p_state == NULL) {
        return MA_INVALID_ARGS;
    }

    /* Find task */
    for (ma_uint32 i = 0; i < p_state->task_count; i++) {
        if (p_state->tasks[i].task_id == task_id) {
            p_state->tasks[i].node_id = node_id;
            p_state->tasks[i].type = task_type;
            p_state->tasks[i].priority = priority;
            p_state->tasks[i].timestamp = ma_timer_now_ms();
            p_state->tasks[i].is_completed = MA_FALSE;
            return MA_SUCCESS;
        }
    }

    /* Add new task if space available */
    if (p_state->task_count < p_state->config.max_tasks) {
        ma_network_task_info* p_task = &p_state->tasks[p_state->task_count];
        p_task->task_id = task_id;
        p_task->node_id = node_id;
        p_task->type = task_type;
        p_task->priority = priority;
        p_task->timestamp = ma_timer_now_ms();
        p_task->is_completed = MA_FALSE;
        p_state->task_count++;
        return MA_SUCCESS;
    }

    return MA_OUT_OF_MEMORY;
}

MA_API ma_result ma_network_protocol_complete_task(ma_network_protocol* p_state, ma_uint32 task_id, ma_uint32 node_id)
{
    if (p_state == NULL) {
        return MA_INVALID_ARGS;
    }

    /* Find task */
    for (ma_uint32 i = 0; i < p_state->task_count; i++) {
        if (p_state->tasks[i].task_id == task_id && p_state->tasks[i].node_id == node_id) {
            p_state->tasks[i].is_completed = MA_TRUE;
            return MA_SUCCESS;
        }
    }

    return MA_NOT_FOUND;
}

MA_API ma_result ma_network_protocol_send_audio_data(ma_network_protocol* p_state, ma_uint32 task_id, ma_uint32 node_id, const void* p_audio_data, ma_uint32 frame_count, ma_uint32 payload_size)
{
    if (p_state == NULL || p_audio_data == NULL) {
        return MA_INVALID_ARGS;
    }

    ma_network_packet_header header;
    MA_ZERO_OBJECT(&header);
    header.protocol_version = MA_NETWORK_PROTOCOL_VERSION;
    header.packet_type = MA_NETWORK_PACKET_TYPE_AUDIO_DATA;
    header.node_id = p_state->config.node_id;
    header.task_id = task_id;
    header.timestamp = ma_timer_now_ms();
    header.frame_count = frame_count;
    header.payload_size = payload_size;

    return ma_network_protocol_send_packet(p_state, &header, p_audio_data);
}
