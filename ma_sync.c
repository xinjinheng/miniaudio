/*
Audio synchronization library for miniaudio.
Choice of public domain or MIT-0. See license statements at the end of this file.
*/

#define MA_SYNC_IMPLEMENTATION
#include "ma_sync.h"

MA_API ma_result ma_sync_manager_config_init(ma_sync_manager_config* p_config)
{
    if (p_config == NULL) {
        return MA_INVALID_ARGS;
    }

    MA_ZERO_OBJECT(p_config);
    p_config->sample_rate = 48000;
    p_config->buffer_size = 128;
    p_config->channels = 2;
    p_config->format = ma_format_f32;
    p_config->enable_notifications = MA_TRUE;

    return MA_SUCCESS;
}

MA_API ma_result ma_sync_manager_init(const ma_sync_manager_config* p_config, ma_sync_manager* p_manager)
{
    if (p_config == NULL || p_manager == NULL) {
        return MA_INVALID_ARGS;
    }

    MA_ZERO_OBJECT(p_manager);
    p_manager->config = *p_config;
    p_manager->device_count = 0;
    p_manager->max_devices = 16;  /* Reasonable default */
    p_manager->master_frame_count = 0;
    p_manager->is_running = MA_FALSE;

    /* Allocate device array */
    p_manager->p_devices = (ma_sync_device*)ma_malloc(sizeof(ma_sync_device) * p_manager->max_devices, NULL);
    if (p_manager->p_devices == NULL) {
        return MA_OUT_OF_MEMORY;
    }

    /* Initialize mutex */
    ma_mutex_init(&p_manager->mutex);

    return MA_SUCCESS;
}

MA_API ma_result ma_sync_manager_uninit(ma_sync_manager* p_manager)
{
    if (p_manager == NULL) {
        return MA_INVALID_ARGS;
    }

    /* Stop all devices */
    p_manager->is_running = MA_FALSE;

    /* Remove all devices */
    for (ma_uint32 i = 0; i < p_manager->device_count; i++) {
        ma_device_uninit(&p_manager->p_devices[i].device);
    }

    /* Free resources */
    ma_free(p_manager->p_devices, NULL);
    ma_mutex_uninit(&p_manager->mutex);

    return MA_SUCCESS;
}

static void ma_sync_device_data_callback(ma_device* p_device, void* p_output, const void* p_input, ma_uint32 frame_count)
{
    ma_sync_device* p_sync_device = (ma_sync_device*)p_device->pUserData;
    ma_sync_manager* p_manager = p_sync_device->p_manager;

    /* Update frame count */
    ma_mutex_lock(&p_manager->mutex);
    p_sync_device->last_frame_count += frame_count;
    ma_mutex_unlock(&p_manager->mutex);

    /* Call original callback if set */
    if (p_sync_device->device.dataCallback != NULL) {
        p_sync_device->device.dataCallback(p_device, p_output, p_input, frame_count);
    }
}

MA_API ma_result ma_sync_manager_add_device(ma_sync_manager* p_manager, const ma_device_config* p_device_config, ma_sync_device* p_sync_device)
{
    if (p_manager == NULL || p_device_config == NULL || p_sync_device == NULL) {
        return MA_INVALID_ARGS;
    }

    ma_mutex_lock(&p_manager->mutex);

    /* Check if we have space for more devices */
    if (p_manager->device_count >= p_manager->max_devices) {
        ma_mutex_unlock(&p_manager->mutex);
        return MA_OUT_OF_MEMORY;
    }

    /* Create a copy of the device config */
    ma_device_config device_config = *p_device_config;

    /* Override the data callback */
    device_config.dataCallback = ma_sync_device_data_callback;
    device_config.pUserData = p_sync_device;

    /* Initialize the device */
    ma_result result = ma_device_init(NULL, &device_config, &p_sync_device->device);
    if (result != MA_SUCCESS) {
        ma_mutex_unlock(&p_manager->mutex);
        return result;
    }

    /* Initialize sync device fields */
    p_sync_device->last_frame_count = 0;
    p_sync_device->sync_offset = 0;
    p_sync_device->is_active = MA_TRUE;
    p_sync_device->p_manager = p_manager;

    /* Add to manager */
    p_manager->p_devices[p_manager->device_count] = *p_sync_device;
    p_manager->device_count++;

    ma_mutex_unlock(&p_manager->mutex);

    return MA_SUCCESS;
}

MA_API ma_result ma_sync_manager_remove_device(ma_sync_manager* p_manager, ma_sync_device* p_sync_device)
{
    if (p_manager == NULL || p_sync_device == NULL) {
        return MA_INVALID_ARGS;
    }

    ma_mutex_lock(&p_manager->mutex);

    /* Find the device */
    ma_uint32 device_index = (ma_uint32)-1;
    for (ma_uint32 i = 0; i < p_manager->device_count; i++) {
        if (&p_manager->p_devices[i] == p_sync_device) {
            device_index = i;
            break;
        }
    }

    if (device_index == (ma_uint32)-1) {
        ma_mutex_unlock(&p_manager->mutex);
        return MA_INVALID_ARGS;
    }

    /* Remove the device */
    ma_device_uninit(&p_sync_device->device);
    p_sync_device->is_active = MA_FALSE;

    /* Shift remaining devices */
    for (ma_uint32 i = device_index; i < p_manager->device_count - 1; i++) {
        p_manager->p_devices[i] = p_manager->p_devices[i + 1];
    }
    p_manager->device_count--;

    ma_mutex_unlock(&p_manager->mutex);

    return MA_SUCCESS;
}

MA_API ma_result ma_sync_manager_sync_devices(ma_sync_manager* p_manager)
{
    if (p_manager == NULL) {
        return MA_INVALID_ARGS;
    }

    ma_mutex_lock(&p_manager->mutex);

    /* Calculate average frame count */
    ma_uint64 total_frames = 0;
    for (ma_uint32 i = 0; i < p_manager->device_count; i++) {
        total_frames += p_manager->p_devices[i].last_frame_count;
    }

    ma_uint64 avg_frames = (p_manager->device_count > 0) ? (total_frames / p_manager->device_count) : 0;

    /* Adjust sync offsets */
    for (ma_uint32 i = 0; i < p_manager->device_count; i++) {
        ma_sync_device* p_device = &p_manager->p_devices[i];
        ma_int64 delta = (ma_int64)avg_frames - (ma_int64)p_device->last_frame_count;
        
        /* Apply small adjustments to avoid large jumps */
        if (delta > 2) {
            p_device->sync_offset += 1;
        } else if (delta < -2) {
            p_device->sync_offset -= 1;
        }
    }

    /* Update master frame count */
    p_manager->master_frame_count = avg_frames;

    ma_mutex_unlock(&p_manager->mutex);

    return MA_SUCCESS;
}

MA_API ma_uint64 ma_sync_manager_get_master_frame_count(ma_sync_manager* p_manager)
{
    if (p_manager == NULL) {
        return 0;
    }

    ma_mutex_lock(&p_manager->mutex);
    ma_uint64 frame_count = p_manager->master_frame_count;
    ma_mutex_unlock(&p_manager->mutex);

    return frame_count;
}

MA_API ma_result ma_sync_manager_update_devices(ma_sync_manager* p_manager)
{
    if (p_manager == NULL) {
        return MA_INVALID_ARGS;
    }

    /* This function would handle dynamic device detection and synchronization */
    /* For now, we'll just call the sync function */
    return ma_sync_manager_sync_devices(p_manager);
}
