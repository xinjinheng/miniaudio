/*
Test file for distributed audio processing network.
*/

#include "miniaudio.h"
#include "ma_sync.h"
#include "ma_ai_noise_reduction.h"
#include "ma_3d_acoustics.h"
#include "ma_adaptive_encoding.h"
#include "ma_distributed_processing.h"

int main()
{
    ma_result result;
    
    /* Test 1: Initialize distributed processing */
    ma_distributed_processing_config dp_config;
    ma_distributed_processing dp_state;
    
    result = ma_distributed_processing_config_init(&dp_config, 1, "test_node", "127.0.0.1", 5000);
    if (result != MA_SUCCESS) {
        printf("Failed to initialize distributed processing config: %s\n", ma_result_description(result));
        return -1;
    }
    
    result = ma_distributed_processing_init(&dp_config, &dp_state);
    if (result != MA_SUCCESS) {
        printf("Failed to initialize distributed processing: %s\n", ma_result_description(result));
        return -1;
    }
    
    printf("Distributed processing initialized successfully\n");
    
    /* Test 2: Initialize AI noise reduction */
    ma_ai_noise_reduction_config nr_config;
    ma_ai_noise_reduction nr_state;
    
    result = ma_ai_noise_reduction_config_init(&nr_config, 44100, 2, ma_format_f32);
    if (result != MA_SUCCESS) {
        printf("Failed to initialize AI noise reduction config: %s\n", ma_result_description(result));
        goto done;
    }
    
    result = ma_ai_noise_reduction_init(&nr_config, &nr_state);
    if (result != MA_SUCCESS) {
        printf("Failed to initialize AI noise reduction: %s\n", ma_result_description(result));
        goto done;
    }
    
    printf("AI noise reduction initialized successfully\n");
    
    /* Test 3: Initialize 3D acoustics */
    ma_3d_acoustics_config ac_config;
    ma_3d_acoustics ac_state;
    
    result = ma_3d_acoustics_config_init(&ac_config, 44100, 2);
    if (result != MA_SUCCESS) {
        printf("Failed to initialize 3D acoustics config: %s\n", ma_result_description(result));
        goto done;
    }
    
    result = ma_3d_acoustics_init(&ac_config, &ac_state);
    if (result != MA_SUCCESS) {
        printf("Failed to initialize 3D acoustics: %s\n", ma_result_description(result));
        goto done;
    }
    
    printf("3D acoustics initialized successfully\n");
    
    /* Test 4: Initialize adaptive encoding */
    ma_adaptive_encoding_config ae_config;
    ma_adaptive_encoding ae_state;
    
    result = ma_adaptive_encoding_config_init(&ae_config, 44100, 2, ma_format_f32);
    if (result != MA_SUCCESS) {
        printf("Failed to initialize adaptive encoding config: %s\n", ma_result_description(result));
        goto done;
    }
    
    result = ma_adaptive_encoding_init(&ae_config, &ae_state);
    if (result != MA_SUCCESS) {
        printf("Failed to initialize adaptive encoding: %s\n", ma_result_description(result));
        goto done;
    }
    
    printf("Adaptive encoding initialized successfully\n");
    
    /* Test 5: Initialize audio sync */
    ma_sync_manager_config sync_config;
    ma_sync_manager sync_state;
    
    result = ma_sync_manager_config_init(&sync_config, 44100, 2, ma_format_f32);
    if (result != MA_SUCCESS) {
        printf("Failed to initialize audio sync config: %s\n", ma_result_description(result));
        goto done;
    }
    
    result = ma_sync_manager_init(&sync_config, &sync_state);
    if (result != MA_SUCCESS) {
        printf("Failed to initialize audio sync: %s\n", ma_result_description(result));
        goto done;
    }
    
    printf("Audio sync initialized successfully\n");
    
    /* Cleanup */
    ma_sync_manager_uninit(&sync_state);
    ma_adaptive_encoding_uninit(&ae_state);
    ma_3d_acoustics_uninit(&ac_state);
    ma_ai_noise_reduction_uninit(&nr_state);
    ma_distributed_processing_uninit(&dp_state);
    
    printf("All modules initialized and cleaned up successfully\n");
    
    return 0;
    
done:
    ma_ai_noise_reduction_uninit(&nr_state);
    ma_distributed_processing_uninit(&dp_state);
    return -1;
}
