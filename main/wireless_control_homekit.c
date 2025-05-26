// Copyright 2024 Espressif Systems (Shanghai) PTE LTD
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at

//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.


#include <stdio.h>
#include <string.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <esp_log.h>

#include <hap.h>
#include <hap_apple_servs.h>
#include <hap_apple_chars.h>
#include <hap_fw_upgrade.h>

#include <app_hap_setup_payload.h>

#include "esp_event.h"
#include "esp_netif.h"

#include "mdns.h"
#include "light_driver.h"

/* Comment out the below line to disable Firmware Upgrades */
#define CONFIG_FIRMWARE_SERVICE

static const char *TAG = "wireless_control_homekit";

#define CONFIG_EXAMPLE_SETUP_CODE    "111-22-111"
#define CONFIG_EXAMPLE_SETUP_ID      "ES34"

/* Mandatory identify routine for the accessory.
 * In a real accessory, something like LED blink should be implemented
 * got visual identification
 */
static int light_identify(hap_acc_t *ha)
{
    ESP_LOGI(TAG, "Accessory identified");
    return HAP_SUCCESS;
}

/* Callback for handling writes on the Light Bulb Service
 */
static int light_write(hap_write_data_t write_data[], int count,
        void *serv_priv, void *write_priv)
{
    int i, ret = HAP_SUCCESS;
    hap_write_data_t *write;
    for (i = 0; i < count; i++) {
        write = &write_data[i];
        /* Setting a default error value */
                *(write->status) = HAP_STATUS_SUCCESS;
        if (!strcmp(hap_char_get_type_uuid(write->hc), HAP_CHAR_UUID_ON)) {
            ESP_LOGI(TAG, "Received Write for Light %s", write->val.b ? "On" : "Off");
            light_bar_set_on(write->val.b);
            light_ring_set_on(write->val.b);
        } else if (!strcmp(hap_char_get_type_uuid(write->hc), HAP_CHAR_UUID_BRIGHTNESS)) {
            ESP_LOGI(TAG, "Received Write for Light Brightness %d", write->val.i);
            light_bar_set_brightness(write->val.i);
            light_ring_set_value(write->val.i);
        } else if (!strcmp(hap_char_get_type_uuid(write->hc), HAP_CHAR_UUID_HUE)) {
            ESP_LOGI(TAG, "Received Write for Light Hue %f", write->val.f);
            light_ring_set_hue((uint16_t)(write->val.f));
        } else if (!strcmp(hap_char_get_type_uuid(write->hc), HAP_CHAR_UUID_SATURATION)) {
            ESP_LOGI(TAG, "Received Write for Light Saturation %f", write->val.f);
            light_ring_set_saturation((uint8_t)(write->val.f));
        } else {
            *(write->status) = HAP_STATUS_RES_ABSENT;
        }
        /* If the characteristic write was successful, update it in hap core
         */
        if (*(write->status) == HAP_STATUS_SUCCESS) {
            hap_char_update_val(write->hc, &(write->val));
        } else {
            /* Else, set the return value appropriately to report error */
            ret = HAP_FAIL;
        }
    }
    return ret;
}

esp_err_t wireless_control_homekit_reset(void)
{
    static bool s_reset_flag = false;

    if (s_reset_flag == true) {
        return ESP_ERR_INVALID_STATE;
    }

    s_reset_flag = true;

    ESP_LOGW(TAG, "Resetting HomeKit");
    hap_reset_to_factory();
    hap_reset_network();
    return ESP_OK;
}

void hap_event_handler(hap_event_t event, void *data)
{
    // switch (event) {
    //     case HAP_EVENT_PAIRING_STARTED:
    //         ESP_LOGI(TAG, "HAP_EVENT_PAIRING_STARTED");
    //         break;
    //     case HAP_EVENT_PAIRING_ABORTED:
    //         ESP_LOGI(TAG, "HAP_EVENT_PAIRING_ABORTED");
    //         break;
    //     case HAP_EVENT_GET_ACC_COMPLETED:
    //         ESP_LOGI(TAG, "HAP_EVENT_GET_ACC_COMPLETED");
    //         break;
    //     default:
    //         ESP_LOGW(TAG, "Unknown event: %d", event);
    //         break;
    // }
}

/*The main thread for handling the Light Bulb Accessory */
esp_err_t wireless_control_homekit_start(const char *device_name)
{
    hap_acc_t *accessory;
    hap_serv_t *service;

    /* Initialize the HAP core */
    hap_init(HAP_TRANSPORT_WIFI);

    /* Initialise the mandatory parameters for Accessory which will be added as
     * the mandatory services internally
     */
    hap_acc_cfg_t cfg = {
        .name = (char *)device_name,
        .manufacturer = "南柯一梦",
        .model = "light",
        .serial_num = "Dream Inception",
        .fw_rev = "0.9.0",
        .hw_rev = "1.0",
        .pv = "1.1.0",
        .identify_routine = light_identify,
        .cid = HAP_CID_LIGHTING,
    };

    /* Create accessory object */
    accessory = hap_acc_create(&cfg);
    if (!accessory) {
        ESP_LOGE(TAG, "Failed to create accessory");
        goto light_err;
    }

    /* Add a dummy Product Data */
    uint8_t product_data[] = {'E','S','P','3','2','H','A','P'};
    // char product_data[] = "Dream Inception";
    // hap_acc_add_product_data(accessory, (uint8_t *)product_data, strlen(product_data));
    hap_acc_add_product_data(accessory, product_data, sizeof(product_data));

    /* Add Wi-Fi Transport service required for HAP Spec R16 */
    hap_acc_add_wifi_transport_service(accessory, 0);

    /* Create the Light Bulb Service. Include the "name" since this is a user visible service  */
    service = hap_serv_lightbulb_create(true);
    if (!service) {
        ESP_LOGE(TAG, "Failed to create LightBulb Service");
        goto light_err;
    }

    uint16_t hue = 0;
    uint8_t saturation = 0;
    uint8_t value = 0;
    light_ring_get_hsv(&hue, &saturation, &value);

    /* Add the optional characteristic to the Light Bulb Service */
    int ret = hap_serv_add_char(service, hap_char_name_create((char *)device_name));
    ret |= hap_serv_add_char(service, hap_char_brightness_create(value));
    ret |= hap_serv_add_char(service, hap_char_hue_create(hue));
    ret |= hap_serv_add_char(service, hap_char_saturation_create(saturation));
    
    if (ret != HAP_SUCCESS) {
        ESP_LOGE(TAG, "Failed to add optional characteristics to LightBulb");
        goto light_err;
    }
    /* Set the write callback for the service */
    hap_serv_set_write_cb(service, light_write);

    hap_register_event_handler(hap_event_handler);
    
    /* Add the Light Bulb Service to the Accessory Object */
    hap_acc_add_serv(accessory, service);

    /* Add the Accessory to the HomeKit Database */
    hap_add_accessory(accessory);

    /* Register a common button for reset Wi-Fi network and reset to factory.
     */

    /* TODO: Do the actual hardware initialization here */

    /* For production accessories, the setup code shouldn't be programmed on to
     * the device. Instead, the setup info, derived from the setup code must
     * be used. Use the factory_nvs_gen utility to generate this data and then
     * flash it into the factory NVS partition.
     *
     * By default, the setup ID and setup info will be read from the factory_nvs
     * Flash partition and so, is not required to set here explicitly.
     *
     * However, for testing purpose, this can be overridden by using hap_set_setup_code()
     * and hap_set_setup_id() APIs, as has been done here.
     */
    /* Unique Setup code of the format xxx-xx-xxx. Default: 111-22-333 */
    hap_set_setup_code(CONFIG_EXAMPLE_SETUP_CODE);
    /* Unique four character Setup Id. Default: ES32 */
    hap_set_setup_id(CONFIG_EXAMPLE_SETUP_ID);
    app_hap_setup_payload(CONFIG_EXAMPLE_SETUP_CODE, CONFIG_EXAMPLE_SETUP_ID, false, cfg.cid);

    /* Enable Hardware MFi authentication (applicable only for MFi variant of SDK) */
    hap_enable_mfi_auth(HAP_MFI_AUTH_HW);

    /* After all the initializations are done, start the HAP core */
    hap_start();

    mdns_hostname_set(device_name);

    return ESP_OK;

light_err:
    hap_acc_delete(accessory);
    return ESP_FAIL;
}

