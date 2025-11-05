/*
Audio synchronization library for miniaudio.
Choice of public domain or MIT-0. See license statements at the end of this file.
*/

#ifndef ma_sync_h
#define ma_sync_h

#include "miniaudio.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
Synchronization manager for keeping multiple audio devices in sync.
*/
typedef struct ma_sync_manager_config {
    ma_uint32 sample_rate;
    ma_uint32 buffer_size;
    ma_uint32 channels;
    ma_format format;
    ma_bool32 enable_notifications;
} ma_sync_manager_config;

typedef struct ma_sync_device {
    ma_device device;
    ma_uint64 last_frame_count;
    ma_uint64 sync_offset;
    ma_bool32 is_active;
    struct ma_sync_manager* p_manager;
} ma_sync_device;

typedef struct ma_sync_manager {
    ma_sync_manager_config config;
    ma_sync_device* p_devices;
    ma_uint32 device_count;
    ma_uint32 max_devices;
    ma_mutex mutex;
    ma_uint64 master_frame_count;
    ma_bool32 is_running;
} ma_sync_manager;

/*
Initialization functions.
*/
MA_API ma_result ma_sync_manager_config_init(ma_sync_manager_config* p_config);
MA_API ma_result ma_sync_manager_init(const ma_sync_manager_config* p_config, ma_sync_manager* p_manager);
MA_API ma_result ma_sync_manager_uninit(ma_sync_manager* p_manager);

/*
Device management functions.
*/
MA_API ma_result ma_sync_manager_add_device(ma_sync_manager* p_manager, const ma_device_config* p_device_config, ma_sync_device* p_sync_device);
MA_API ma_result ma_sync_manager_remove_device(ma_sync_manager* p_manager, ma_sync_device* p_sync_device);
MA_API ma_result ma_sync_manager_update_devices(ma_sync_manager* p_manager);

/*
Synchronization functions.
*/
MA_API ma_result ma_sync_manager_sync_devices(ma_sync_manager* p_manager);
MA_API ma_uint64 ma_sync_manager_get_master_frame_count(ma_sync_manager* p_manager);

/*
Notification callback for device events.
*/
typedef void (*ma_sync_notification_callback)(ma_sync_manager* p_manager, ma_sync_device* p_sync_device, ma_device_notification_type type);

#ifdef __cplusplus
}
#endif

#endif /* ma_sync_h */
