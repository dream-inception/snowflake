// Copyright 2024 Espressif Systems (Shanghai) PTE LTD
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#pragma once

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <sys/param.h>
#include "esp_wifi.h"

#ifdef __cplusplus
extern "C"
{
#endif

typedef enum {
    CSI_DETECT_STATUS_INVALID = -1,
    CSI_DETECT_STATUS_NO      = 0,
    CSI_DETECT_STATUS_YES     = 1,
} csi_detect_status_t;

typedef void (*csi_detect_cb_t)(csi_detect_status_t move_status);


typedef struct {
    float sensitivity;          /**< Sensitivity of detecting radar */
    uint32_t interval;           /**< The interval of detecting radar, unit: ms */
    csi_detect_cb_t func_cb;     /**< Radar status callback */
} csi_detect_config_t;

esp_err_t csi_detect_start(const csi_detect_config_t *config);

bool csi_detect_is_started(void);

esp_err_t csi_detect_stop(void);

#ifdef __cplusplus
}
#endif
