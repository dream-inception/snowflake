/* MQTT (over TCP) Example

   This example code is in the Public Domain (or CC0 licensed, at your option.)

   Unless required by applicable law or agreed to in writing, this
   software is distributed on an "AS IS" BASIS, WITHOUT WARRANTIES OR
   CONDITIONS OF ANY KIND, either express or implied.
*/

#include <stdio.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "esp_wifi.h"
#include "esp_system.h"
#include "nvs_flash.h"
#include "esp_event.h"
#include "esp_netif.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "freertos/queue.h"

#include "lwip/sockets.h"
#include "lwip/dns.h"
#include "lwip/netdb.h"

#include "esp_log.h"
#include "mqtt_client.h"

#include "light_driver.h"

#define CONFIG_BROKER_URL   "mqtt://bemfa.com:9501"
// #define CONFIG_CLIENT_ID    "752be81e81884d6fa4b18c5417aa47d8"
// #define CONFFIG_DEVICE_NAME "snowflake_light" // device name, can be modified at will
// #define CONFIG_DEVICE_TYPE  "002" // 001: socket, 002: light, 003: fan, 004: sensor, 005: air-conditioner, 006: switch, 009: curtain
#define CONFIG_PROTOCOL     "1.1" // mqtt: 1.1, tcp: 3.1
static const char *TAG = "connect_bemfa";
static char *g_topic = NULL;
static char *g_client_id = NULL;

static void process_and_handle_command(const char *command_str, size_t len)
{
    if (command_str == NULL) {
        ESP_LOGE(TAG, "Received NULL command");
        return;
    }

    char *cmd_copy = calloc(1, len + 1);
    memcpy(cmd_copy, command_str, len);

    if (strncmp(cmd_copy, "on#", 3) == 0) {
        // 命令格式: on#brightness 或 on#brightness#rgb
        char *token;

        token = strtok(cmd_copy, "#");
        token = strtok(NULL, "#"); // brightness
        if (token) {
            uint8_t brightness = atoi(token);
            token = strtok(NULL, "#"); // rgb
            if (token) {
                uint32_t rgb = strtoul(token, NULL, 10);
                ESP_LOGW(TAG, "RGB: %x", rgb);

                uint16_t hue;
                uint8_t saturation;
                uint8_t value;
                led_rgb2hsv((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF, &hue, &saturation, &value);
                ESP_LOGI(TAG, "RGB: R=%u, G=%u, B=%u", (rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);
                ESP_LOGI(TAG, "HSV: H=%u, S=%u, V=%u", hue, saturation, value);
                light_ring_set_hsv(hue, saturation, value);
            } else {
                light_ring_set_value(brightness);
                light_bar_set_brightness(brightness);
            }
        }
    } else if (strcmp(cmd_copy, "on") == 0) {
        light_ring_set_on(true);
        light_bar_set_on(true);
    }  else if (strcmp(cmd_copy, "off") == 0) {
        light_ring_set_on(false);
        light_bar_set_on(false);
        ESP_LOGI(TAG, "Command: off");
    } else {
        ESP_LOGE(TAG, "Unknown command: %.*s", len, command_str);
    }

    free(cmd_copy);
}

/*
 * @brief Event handler registered to receive MQTT events
 *
 *  This function is called by the MQTT client event loop.
 *
 * @param handler_args user data registered to the event.
 * @param base Event base for the handler(always MQTT Base in this example).
 * @param event_id The id for the received event.
 * @param event_data The data for the event, esp_mqtt_event_handle_t.
 */

// https://cloud.bemfa.com/docs/src/speaker_mi.html#%E7%81%AF%E7%B1%BB
static void mqtt_event_handler(void *handler_args, esp_event_base_t base, int32_t event_id, void *event_data)
{
    ESP_LOGD(TAG, "Event dispatched from event loop base=%s, event_id=%" PRIi32 "", base, event_id);
    esp_mqtt_event_handle_t event = event_data;
    esp_mqtt_client_handle_t client = event->client;
    int msg_id;
    switch ((esp_mqtt_event_id_t)event_id) {
    case MQTT_EVENT_CONNECTED:
        ESP_LOGI(TAG, "MQTT_EVENT_CONNECTED");
        msg_id = esp_mqtt_client_subscribe(client, g_topic, 0);
        ESP_LOGI(TAG, "sent subscribe successful, msg_id=%d", msg_id);
        break;

    case MQTT_EVENT_DISCONNECTED:
        ESP_LOGI(TAG, "MQTT_EVENT_DISCONNECTED");
        break;

    case MQTT_EVENT_SUBSCRIBED:
        ESP_LOGI(TAG, "MQTT_EVENT_SUBSCRIBED, msg_id=%d", event->msg_id);
        break;
    case MQTT_EVENT_UNSUBSCRIBED:
        ESP_LOGI(TAG, "MQTT_EVENT_UNSUBSCRIBED, msg_id=%d", event->msg_id);
        break;
    case MQTT_EVENT_PUBLISHED:
        ESP_LOGI(TAG, "MQTT_EVENT_PUBLISHED, msg_id=%d", event->msg_id);
        break;
    case MQTT_EVENT_DATA:
        ESP_LOGI(TAG, "MQTT_EVENT_DATA");
        printf("TOPIC=%.*s\r\n", event->topic_len, event->topic);
        printf("DATA=%.*s\r\n", event->data_len, event->data);
        process_and_handle_command(event->data, event->data_len);
        break;
    case MQTT_EVENT_ERROR:
        ESP_LOGI(TAG, "MQTT_EVENT_ERROR");
        if (event->error_handle->error_type == MQTT_ERROR_TYPE_TCP_TRANSPORT) {
            ESP_LOGI(TAG, "Last errno string (%s)", strerror(event->error_handle->esp_transport_sock_errno));
        }
        break;
    default:
        ESP_LOGI(TAG, "Other event id:%d", event->event_id);
        break;
    }
}

static void wifi_event_handler(void *arg, esp_event_base_t event_base,
                               int32_t event_id, void *event_data)
{
   static esp_mqtt_client_handle_t s_client = NULL;
    // ESP_LOGW(TAG, "event_base: %s, event_id: %ld", event_base, event_id);
    switch (event_id) {
        case IP_EVENT_STA_GOT_IP: {
            if (s_client == NULL) {
                ESP_LOGW(TAG, "bemfa is start");
                esp_mqtt_client_config_t mqtt_cfg = {
                    .broker.address.uri = CONFIG_BROKER_URL,
                    .credentials.client_id = g_client_id,
                };  
                esp_mqtt_client_handle_t s_client = esp_mqtt_client_init(&mqtt_cfg);
                /* The last argument may be used to pass data to the event handler, in this example mqtt_event_handler */
                esp_mqtt_client_register_event(s_client, ESP_EVENT_ANY_ID, mqtt_event_handler, NULL);
                esp_mqtt_client_start(s_client);
            }
            break;
        }

        case WIFI_EVENT_STA_DISCONNECTED:
            if (s_client != NULL) {
                esp_mqtt_client_destroy(s_client);
                s_client = NULL;
            }
            break;
        
        default:
            break;
    }
}

void wireless_control_bemfa_start(const char *topic, const char *client_id)
{
    asprintf(&g_topic, "%s", topic);
    asprintf(&g_client_id, "%s", client_id);

    ESP_LOGW(TAG, "Topic: %s", g_topic);
    ESP_LOGW(TAG, "Client ID: %s", g_client_id);

    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL));
}
