
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdlib.h>
#include <time.h>
#include <sys/param.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/timers.h"

#include "esp_log.h"
#include "esp_err.h"
#include "esp_random.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_mac.h"
#include "esp_netif.h"

#include "qrcode.h"

#include "storage.h"
#include "touchpad_button.h"
#include "touchpad_sensor.h"
#include "speech_recognition.h"
#include "ble_hid_device.h"
#include "wifi.h"
#include "wifi_sntp.h"

#include "buzzer.h"
#include "light_driver.h"
#include "wireless_control.h"

#include "csi_detect.h"

#define GPIO_BEEP                    GPIO_NUM_15

#define GPIO_TOUCH_TOP_LEFT          GPIO_NUM_1
#define GPIO_TOUCH_TOP_RIGHT         GPIO_NUM_2

#define GPIO_TOUCH_BOOTOM_RIGHT      GPIO_NUM_4
#define GPIO_TOUCH_BOOTOM_LEFT       GPIO_NUM_5

#define GPIO_TOUCH_CENTER            GPIO_NUM_9
#define GPIO_TOUCH_CENTER_LEFT       GPIO_NUM_3

#define GPIO_TOUCH_CENTER_RIGHT      GPIO_NUM_6

#define GPIO_MIC_SD                  GPIO_NUM_10
#define GPIO_MIC_CLK                 GPIO_NUM_11
#define GPIO_MIC_WS                  GPIO_NUM_14

#define TOUCHPAD_BUTTON_RESET_NUM    3

#define DEVICE_NAME                  "snowflake"

#define STORAGE_NAMESPACE            DEVICE_NAME

#define STA_CONNECTED_CLOSE_SOFTAP   0

typedef enum {
    COMMANDS_ID_WAKEWORD_REMOVED,
    COMMANDS_ID_WAKEWORD_ADDED,

    COMMANDS_ID_LING_ON,
    COMMANDS_ID_LIGTH_OFF,
    COMMANDS_ID_LIGTH_INCREASE_BRIGHTNESS,
    COMMANDS_ID_LIGTH_DECREASE_BRIGHTNESS,
    COMMANDS_ID_LIGTH_INCREASE_TEMPERATURE,
    COMMANDS_ID_LIGTH_DECREASE_TEMPERATURE,
    COMMANDS_ID_LIGTH_MAX_BRIGHTNESS,
    COMMANDS_ID_LIGTH_MIN_BRIGHTNESS,

    COMMANDS_ID_BLE_PHOTOGRAPH,
    COMMANDS_ID_BLE_VIDEOTAPE_START,
    COMMANDS_ID_BLE_VIDEOTAPE_STOP,

    COMMANDS_ID_MUSIC_RHYTHM,
    // COMMANDS_ID_CLOCK_SHOW,

    // COMMANDS_ID_WIFI_RESET,

    COMMANDS_ID_MAX,
} commands_id_t;

typedef struct {
    commands_id_t id;
    const char *name;
    const char *voice[4];
} commands_t;

// https://zhongwenzhuanpinyin.bmcx.com/
static const commands_t g_commands[] = {
    {COMMANDS_ID_WAKEWORD_REMOVED, "wakeword_removed", {"qu chu huan xing ci", "shan chu huan xing ci", "mian huan xing", "que qiu huan xing ci"}},
    {COMMANDS_ID_WAKEWORD_ADDED, "wakeword_added", {"zeng jia huan xing ci", "tian jia huan xing ci", "huan xing mo shi"}},

    {COMMANDS_ID_LING_ON, "light_on", {"da kai dian deng", "kai deng"}},
    {COMMANDS_ID_LIGTH_OFF, "light_off", {"guan bi dian deng", "guan deng"}},
    {COMMANDS_ID_LIGTH_INCREASE_BRIGHTNESS, "increase_brightness", {"zeng jia liang du", "liang yi dian"}},
    {COMMANDS_ID_LIGTH_DECREASE_BRIGHTNESS, "decrease_brightness", {"jian shao liang du", "an yi dian"}},
    {COMMANDS_ID_LIGTH_INCREASE_TEMPERATURE, "increase_temperature", {"zeng jia se wen", "nuan yi dian"}},
    {COMMANDS_ID_LIGTH_DECREASE_TEMPERATURE, "decrease_temperature", {"jian shao se wen", "leng yi dian"}},
    {COMMANDS_ID_LIGTH_MAX_BRIGHTNESS, "max_brightness", {"zui da liang du", "zui qiang deng guang"}},
    {COMMANDS_ID_LIGTH_MIN_BRIGHTNESS, "min_brightness", {"zui xiao liang du", "wei ruo liang du"}},

    {COMMANDS_ID_BLE_PHOTOGRAPH, "photograph", {"pai zhao", "pai zhang zhao pian ", "qie zi", "pai zao"}},
    {COMMANDS_ID_BLE_VIDEOTAPE_START, "videotape_start", {"lu xiang", "kai shi lu xiang", "she xiang", "she ying"}},
    {COMMANDS_ID_BLE_VIDEOTAPE_STOP, "videotape_stop", {"ting zhi", "ting zhi lu xiang", "ting zhi she xiang", "ting zhi she ying"}},

    {COMMANDS_ID_MUSIC_RHYTHM, "mode_music_rhythm", {"yin yue lv dong mo shi", "yin yue lv dong"}},
    // {COMMANDS_ID_CLOCK_SHOW, "mode_clock_show", {"shi zhong mo shi", "shi zhong xian shi", "xian shi shi jian"}},

    // {COMMANDS_ID_WIFI_RESET, "wifi_reset", {"chong zhi wai huai", "chong zhi she bei", "hui fu chu chang she zhi"}},
};

typedef struct {
    char device_name[32];

    char router_ssid[32];
    char router_password[64];

    bool nightlight_enable;
    bool nightlight_alarm_flag;
    uint32_t nightlight_sleep_hour;
    uint32_t nightlight_sleep_minute;
    uint32_t nightlight_wake_hour;
    uint32_t nightlight_wake_minute;

    bool voice_wakeword_enable;
    bool ble_hid_enable;
    bool homekit_enable;
    bool bamfa_enable;
    bool csi_detect_enable;
} snowflake_config_t;

static const char *TAG = "app_main";

static snowflake_config_t g_snowflake_config = {
    .device_name                = DEVICE_NAME,

    .nightlight_enable          = true,
    .nightlight_alarm_flag      = false,
    .nightlight_sleep_hour      = 00,
    .nightlight_sleep_minute    = 00,
    .nightlight_wake_hour       = 06,
    .nightlight_wake_minute     = 00,

    .voice_wakeword_enable      = false,
    .ble_hid_enable             = true,
    .homekit_enable             = true,
    .bamfa_enable               = true,
    .csi_detect_enable          = false,
};

esp_err_t snowflake_set_nightlight(time_t sleep_time, time_t wake_time, bool csi_detect_enable)
{
    struct tm sleep_tm = *localtime(&sleep_time);
    struct tm wake_tm = *localtime(&wake_time);

    g_snowflake_config.nightlight_sleep_hour = sleep_tm.tm_hour;
    g_snowflake_config.nightlight_sleep_minute = sleep_tm.tm_min;
    g_snowflake_config.nightlight_wake_hour = wake_tm.tm_hour;
    g_snowflake_config.nightlight_wake_minute = wake_tm.tm_min;

    g_snowflake_config.csi_detect_enable = csi_detect_enable;

    return storage_set(STORAGE_NAMESPACE, &g_snowflake_config, sizeof(snowflake_config_t));
}

esp_err_t snowfloake_set_router(const char *ssid, const char *password)
{
    strlcpy(g_snowflake_config.router_ssid, ssid, 32);
    strlcpy(g_snowflake_config.router_password, password, 64);
    return storage_set(STORAGE_NAMESPACE, &g_snowflake_config, sizeof(snowflake_config_t));
}

esp_err_t snowflake_get_router(char *ssid, char *password)
{
    strlcpy(ssid, g_snowflake_config.router_ssid, 32);
    strlcpy(password, g_snowflake_config.router_password, 64);

    return ESP_OK;
}

// https://chatgpt.com/share/2c5c8866-6223-43cb-9047-31535a7cefbb
static void voice_control_task(void *arg)
{
    while (1) {
        int *audio_data;
        size_t audio_len;

        bool wakenet_flag = false;

        esp_err_t ret = speech_mic_record(&audio_data, &audio_len);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "ear mic record failed, ret: %s", esp_err_to_name(ret));
            break;
        }

        light_mode_t light_mode;
        light_get_mode(&light_mode);
        if (light_mode == LIGHT_MODE_AUDIO_RESPONSIVE) {
            light_music_rhythm(audio_data, audio_len / 4);
            continue;
        }

        for (int x = 0; x < audio_len / 16; x++) {
            int s1 = ((audio_data[x * 4] + audio_data[x * 4 + 1]) >> 13) & 0x0000FFFF;
            int s2 = ((audio_data[x * 4 + 2] + audio_data[x * 4 + 3]) << 3) & 0xFFFF0000;
            audio_data[x] = s1 | s2;
        }

        ret = speech_recognition_wakenet((const int16_t *)audio_data, audio_len, &wakenet_flag);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "ear recognition wakenet failed, ret: %s", esp_err_to_name(ret));
            break;
        }

        if (g_snowflake_config.voice_wakeword_enable && !wakenet_flag) {
            continue;
        }

        while (true) {
            ret = speech_mic_record(&audio_data, &audio_len);
            if (ret != ESP_OK) {
                ESP_LOGE(TAG, "ear mic record failed, ret: %s", esp_err_to_name(ret));
                break;
            }

            light_mode_t light_mode;
            light_get_mode(&light_mode);
            if (light_mode == LIGHT_MODE_AUDIO_RESPONSIVE) {
                light_music_rhythm(audio_data, audio_len / 4);
                continue;
            }

            for (int x = 0; x < audio_len / 16; x++) {
                int s1 = ((audio_data[x * 4] + audio_data[x * 4 + 1]) >> 13) & 0x0000FFFF;
                int s2 = ((audio_data[x * 4 + 2] + audio_data[x * 4 + 3]) << 3) & 0xFFFF0000;
                audio_data[x] = s1 | s2;
            }

            commands_id_t commands_id;
            ret = speech_recognition_command((const int16_t *)audio_data, audio_len, (int *)&commands_id);

            if (ret == ESP_ERR_TIMEOUT) {
                break;
            } else if (ret == ESP_ERR_NOT_FINISHED) {
                continue;
            }

            ESP_LOGI(TAG, "recognition command: %s", g_commands[commands_id].name);

            switch (commands_id) {
            case COMMANDS_ID_WAKEWORD_REMOVED:
                g_snowflake_config.voice_wakeword_enable = false;
                storage_set(STORAGE_NAMESPACE, &g_snowflake_config, sizeof(snowflake_config_t));
                light_indicator_blink_rgb(255, 0, 0, 1000);
                break;
            case COMMANDS_ID_WAKEWORD_ADDED:
                g_snowflake_config.voice_wakeword_enable = true;
                storage_set(STORAGE_NAMESPACE, &g_snowflake_config, sizeof(snowflake_config_t));
                light_indicator_blink_rgb(0, 255, 0, 2000);
                break;
            case COMMANDS_ID_LING_ON:
                light_bar_set_on(true);
                break;
            case COMMANDS_ID_LIGTH_OFF:
                light_bar_set_on(false);
                break;
            case COMMANDS_ID_LIGTH_INCREASE_BRIGHTNESS: {
                uint8_t brightness = 0;
                light_bar_get_brightness(&brightness);
                light_bar_set_brightness(MIN(brightness + 20, 100));
                break;
            }
            case COMMANDS_ID_LIGTH_DECREASE_BRIGHTNESS: {
                uint8_t brightness = 0;
                light_bar_get_brightness(&brightness);
                light_bar_set_brightness(MAX(brightness - 20, 5));
                break;
            }
            case COMMANDS_ID_LIGTH_INCREASE_TEMPERATURE: {
                uint8_t temperature = 0;
                light_bar_get_temperature(&temperature);
                light_bar_set_temperature(MIN(temperature + 20, 100));
                break;
            }
            case COMMANDS_ID_LIGTH_DECREASE_TEMPERATURE: {
                uint8_t temperature = 0;
                light_bar_get_temperature(&temperature);
                light_bar_set_temperature(MAX(temperature - 20, 0));
                break;
            }
            case COMMANDS_ID_LIGTH_MAX_BRIGHTNESS:
                light_bar_set_brightness(100);
                break;
            case COMMANDS_ID_LIGTH_MIN_BRIGHTNESS:
                light_bar_set_brightness(5);
                break;

            case COMMANDS_ID_BLE_PHOTOGRAPH:
                if (!ble_hid_is_connected()) {
                    ret = ESP_ERR_INVALID_STATE;
                    break;
                }

                light_indicator_set_rgb(255, 255, 255);
                ble_hid_consumer_send(BLE_HID_CONSUMER_BUTTON_VOLUME_DOWN, true);
                vTaskDelay(100 / portTICK_PERIOD_MS);
                ble_hid_consumer_send(BLE_HID_CONSUMER_BUTTON_VOLUME_DOWN, false);
                light_indicator_set_rgb(0, 0, 0);
                break;
            case COMMANDS_ID_BLE_VIDEOTAPE_START:
                if (!ble_hid_is_connected()) {
                    ret = ESP_ERR_INVALID_STATE;
                    break;
                }

                light_indicator_set_rgb(255, 0, 0);
                ble_hid_consumer_send(BLE_HID_CONSUMER_BUTTON_VOLUME_UP, true);
                break;
            case COMMANDS_ID_BLE_VIDEOTAPE_STOP:
                if (!ble_hid_is_connected()) {
                    ret = ESP_ERR_INVALID_STATE;
                    break;
                }

                ble_hid_consumer_send(BLE_HID_CONSUMER_BUTTON_VOLUME_UP, false);
                light_indicator_set_rgb(0, 0, 0);
                break;

            // case COMMANDS_ID_WIFI_RESET:
            //     light_indicator_blink_rgb(255, 0, 0, 10000);
            //     buzzer_play_beep(BEEP_WARNING);

            //     wireless_control_homekit_reset();
            //     storage_erase(NULL);
            //     break;

            // case COMMANDS_ID_CLOCK_SHOW:
            //     light_set_mode(LIGHT_MODE_CLOCK_SIMULATION);
            //     break;

            case COMMANDS_ID_MUSIC_RHYTHM:
                light_set_mode(LIGHT_MODE_AUDIO_RESPONSIVE);
                break;

            default:
                break;
            }

            if(ret == ESP_OK) {
                buzzer_play_beep(BEEP_SUCCESS);
            }
        }
    }

    vTaskDelete(NULL);
}

#define NIGHTLIGHT_OFF_TIMEOUT    15 * 60 * 1000 // 30 minutes
#define NIGHTLIGHT_ALARM_TIMEOUT  15 * 60 * 1000 // 30 minutes

static bool nightlight_is_sleep_time()
{
    if (!g_snowflake_config.nightlight_enable || !sntp_check()) {
        return false;
    }

    time_t now;
    time(&now);
    struct tm timeinfo;
    localtime_r(&now, &timeinfo);

    if (timeinfo.tm_hour * 60 + timeinfo.tm_min > g_snowflake_config.nightlight_sleep_hour * 60 + g_snowflake_config.nightlight_sleep_minute
            && timeinfo.tm_hour * 60 + timeinfo.tm_min < g_snowflake_config.nightlight_wake_hour * 60 + g_snowflake_config.nightlight_wake_minute
       ) {
        return true;
    }

    return false;
}

typedef enum {
    NIGHTLIGHT_EVENT_NONE = 0,

    NIGHTLIGHT_LINGHT_ON,
    NIGHTLIGHT_LINGHT_OFF,

    NIGHTLIGHT_ALARM_OFF,

    NIGHTLIGHT_CSI_DETECT,

    NIGHTLIGHT_EVENT_MAX,
} nightlight_event_t;

static QueueHandle_t g_nightlight_queue = NULL;


void csi_detect(csi_detect_status_t move_status)
{
    static uint32_t s_move_timestamp = 0;
    if (move_status == CSI_DETECT_STATUS_YES) {
        light_indicator_set_rgb(0, 255, 0);
        s_move_timestamp = esp_log_timestamp();
    } else if (s_move_timestamp && esp_log_timestamp() - s_move_timestamp > 2000) {
        light_indicator_set_rgb(0, 0, 0);
        s_move_timestamp = 0;
    }

#define MOVE_STATUS_BUFFER_SIZE     30
    static csi_detect_status_t s_move_status_count = 0;
    static csi_detect_status_t s_move_status_buffer[MOVE_STATUS_BUFFER_SIZE] = {CSI_DETECT_STATUS_INVALID};
    s_move_status_buffer[s_move_status_count++ % MOVE_STATUS_BUFFER_SIZE] = move_status;

    uint32_t move_count = 0;
    static uint32_t s_nightlight_last_report_timestemp = 0;
    nightlight_event_t nightlight_event = NIGHTLIGHT_EVENT_NONE;

    for (int i = 0; i < MOVE_STATUS_BUFFER_SIZE; i++) {
        if (s_move_status_buffer[i] == CSI_DETECT_STATUS_YES) {
            move_count++;
        }
    }

    ESP_LOGI(TAG, "move_count: %d, status: %d, s_nightlight_last_report: %d", move_count, move_status, s_nightlight_last_report_timestemp);


    if (move_count >= 10) {
        nightlight_event = NIGHTLIGHT_CSI_DETECT;
    } else {
        s_nightlight_last_report_timestemp = esp_log_timestamp();
    }

    if ((s_nightlight_last_report_timestemp && esp_log_timestamp() - s_nightlight_last_report_timestemp > 1000)
            && nightlight_event != NIGHTLIGHT_EVENT_NONE) {
        xQueueSend(g_nightlight_queue, &nightlight_event, 0);
        s_nightlight_last_report_timestemp = esp_log_timestamp();
    }
}


static void nightlight_task(void *arg)
{
    while (1) {
        nightlight_event_t nightlight_event = NIGHTLIGHT_EVENT_NONE;
        xQueueReceive(g_nightlight_queue, &nightlight_event, pdMS_TO_TICKS(1000));

        if (!g_snowflake_config.nightlight_enable || !sntp_check()) {
            continue;
        }

        struct tm timeinfo;
        char strftime_buf[64];
        time_t now;
        time(&now);
        localtime_r(&now, &timeinfo);
        strftime(strftime_buf, sizeof(strftime_buf), "%c", &timeinfo);
        // ESP_LOGI(TAG, "The current date/time in Shanghai is: %s, now: %d, EVENT: %d", strftime_buf, now, nightlight_event);

        /**
         * @brief CSI detect enable
         *
         */
        if (g_snowflake_config.csi_detect_enable
                && timeinfo.tm_hour * 60 + timeinfo.tm_min > g_snowflake_config.nightlight_sleep_hour * 60 + g_snowflake_config.nightlight_sleep_minute
                && timeinfo.tm_hour * 60 + timeinfo.tm_min < g_snowflake_config.nightlight_wake_hour * 60 + g_snowflake_config.nightlight_wake_minute + NIGHTLIGHT_ALARM_TIMEOUT / 60 / 1000) {
            csi_detect_config_t csi_config = {
                .interval = 250,
                .func_cb = csi_detect,
            };

            if (csi_detect_start(&csi_config) == ESP_OK) {
                if (g_snowflake_config.ble_hid_enable) {
                    ble_hid_device_init(g_snowflake_config.device_name);
                }

            } else {
                csi_detect_stop();
                if (g_snowflake_config.ble_hid_enable) {
                    ble_hid_device_deinit();
                }
            }
        }

        if (timeinfo.tm_hour * 60 + timeinfo.tm_min > g_snowflake_config.nightlight_sleep_hour * 60 + g_snowflake_config.nightlight_sleep_minute
                && timeinfo.tm_hour * 60 + timeinfo.tm_min < g_snowflake_config.nightlight_wake_hour * 60 + g_snowflake_config.nightlight_wake_minute + NIGHTLIGHT_ALARM_TIMEOUT / 60 / 1000) {
            csi_detect_config_t csi_config = {
                .interval = 250,
                .func_cb = csi_detect,
            };

            if (csi_detect_start(&csi_config) == ESP_OK) {
                if (g_snowflake_config.ble_hid_enable) {
                    ble_hid_device_init(g_snowflake_config.device_name);
                }

            } else {
                csi_detect_stop();
                if (g_snowflake_config.ble_hid_enable) {
                    ble_hid_device_deinit();
                }
            }
        }

        /**
         * @brief Nightlight alarm
         *
         */
        static uint32_t s_nightlight_alarm_start = 0;
        static uint32_t s_nightlight_alarm_stop = 0;
        static uint32_t nightlight_alarm_volume = 10;

        // ESP_LOGW(TAG, "timeinfo.tm_hour: %d, g_snowflake_config.nightlight_wake_hour: %d, timeinfo.tm_min: %d, g_snowflake_config.nightlight_wake_minute: %d",
        //                  timeinfo.tm_hour, g_snowflake_config.nightlight_wake_hour, timeinfo.tm_min, g_snowflake_config.nightlight_wake_minute);
        if (timeinfo.tm_hour == g_snowflake_config.nightlight_wake_hour
                && timeinfo.tm_min >= g_snowflake_config.nightlight_wake_minute) {
            // ESP_LOGE(TAG, "nightlight_event: %d, s_nightlight_alarm_start: %d, s_nightlight_alarm_stop: %d, timestamp: %d",
            // nightlight_event, s_nightlight_alarm_start, s_nightlight_alarm_stop, esp_log_timestamp());

            if (s_nightlight_alarm_start == 0) {
                s_nightlight_alarm_start = esp_log_timestamp();
                s_nightlight_alarm_stop  = s_nightlight_alarm_start + NIGHTLIGHT_ALARM_TIMEOUT;

                light_bar_set_cwt(100, 50, 60 * 1000);

                if (g_snowflake_config.ble_hid_enable) {
                    ESP_LOGW(TAG, "ble_hid_device_deinit");
                    ble_hid_device_deinit();
                }

            } else if (s_nightlight_alarm_stop && esp_log_timestamp() - s_nightlight_alarm_start > 60 * 1000) {
                buzzer_set_volume(MIN(++nightlight_alarm_volume, 100));
                buzzer_play_song(SONG_PAINTER, PLAY_MODE_CONTINUOUS);

                static bool s_light_bar_on = false;

                if (s_light_bar_on) {
                    light_bar_set_cwt(100, 50, 0);
                    light_ring_set_hsv(0, 0, 100);
                } else {
                    light_bar_set_cwt(0, 0, 0);
                    light_ring_set_hsv(0, 0, 0);
                }

                s_light_bar_on = !s_light_bar_on;

                ESP_LOGE(TAG, "nightlight_event: %d, light_bar_set_cwt, on: %d", nightlight_event, s_light_bar_on);
            }

            if ((s_nightlight_alarm_stop && esp_log_timestamp() >= s_nightlight_alarm_stop)
                    || nightlight_event == NIGHTLIGHT_LINGHT_OFF
                    || nightlight_event == NIGHTLIGHT_CSI_DETECT
               ) {
                ESP_LOGE(TAG, "nightlight_event: %d, light_bar_set_cwt", nightlight_event);
                light_bar_set_on(false);
                light_ring_set_on(false);
                buzzer_pause_song(true);
                buzzer_set_volume(50);
                s_nightlight_alarm_stop = 0;
            }

            continue;
        } else {
            s_nightlight_alarm_start = 0;
        }

        /**
         * @brief Nightlight sleep time
         *
         */
        static uint32_t s_nightlight_sleep_timestamp = 0;
        static uint32_t s_nightlight_light_timestamp = 0;

        if (timeinfo.tm_hour < g_snowflake_config.nightlight_wake_hour
                && timeinfo.tm_hour * 60 + timeinfo.tm_min >= g_snowflake_config.nightlight_sleep_hour * 60 + g_snowflake_config.nightlight_sleep_minute
                && timeinfo.tm_hour * 60 + timeinfo.tm_min < g_snowflake_config.nightlight_wake_hour * 60 + g_snowflake_config.nightlight_wake_minute) {
            if (s_nightlight_sleep_timestamp == 0) {
                csi_detect_config_t csi_config = {
                    .interval = 250,
                    .func_cb = csi_detect,
                };

                csi_detect_start(&csi_config);

                if (g_snowflake_config.ble_hid_enable) {
                    ESP_LOGW(TAG, "ble_hid_device_deinit");
                    ble_hid_device_deinit();
                }

                s_nightlight_sleep_timestamp = esp_log_timestamp();
            } else {
                ESP_LOGW(TAG, "esp_log_timestamp: %d, s_nightlight_light_timestamp: %d, speed: %d", esp_log_timestamp(), s_nightlight_light_timestamp, esp_log_timestamp() - s_nightlight_light_timestamp);
                if (nightlight_event == NIGHTLIGHT_LINGHT_ON
                        || nightlight_event == NIGHTLIGHT_CSI_DETECT) {
                    ESP_LOGW(TAG, "nightlight_event: %d, light_bar_set_cwt", nightlight_event);

                    light_bar_set_cwt(100, 100, 3000);
                    s_nightlight_light_timestamp = esp_log_timestamp();
                } else if ((s_nightlight_light_timestamp && esp_log_timestamp() - s_nightlight_light_timestamp > 10 * 1000)
                           || nightlight_event == NIGHTLIGHT_LINGHT_OFF
                          ) {
                    ESP_LOGW(TAG, "nightlight_event: %d, light_bar_set_cwt", nightlight_event);
                    light_bar_set_cwt(0, 0, 1000);
                    s_nightlight_light_timestamp = 0;
                }
            }

            bool bar_on = false;
            light_bar_get_on(&bar_on);
            bool ring_on = false;
            light_ring_get_on(&ring_on);
            static uint32_t s_nightlight_off_timestamp = 0;

            if (bar_on || ring_on) {
                if (esp_log_timestamp() - s_nightlight_off_timestamp > NIGHTLIGHT_OFF_TIMEOUT) {
                    light_bar_set_on(false);
                    light_ring_set_on(false);
                }
            } else {
                s_nightlight_off_timestamp = esp_log_timestamp();
            }

            continue;
        } else {
            s_nightlight_sleep_timestamp = 0;
        }
    }

    vTaskDelete(NULL);
}

static void touchpad_button_cb(gpio_num_t gpio, touchpad_button_event_t event)
{
    ESP_LOGI(TAG, "Touch Button[%d] Event[%d]", gpio, event);

    if (nightlight_is_sleep_time()) {
        nightlight_event_t nightlight_event = NIGHTLIGHT_EVENT_NONE;

        if (event == TOUCHPAD_BUTTON_EVT_ON_PRESS) {
            nightlight_event = NIGHTLIGHT_LINGHT_ON;
        } else if (event == TOUCHPAD_BUTTON_EVT_ON_LONGPRESS) {
            nightlight_event = NIGHTLIGHT_LINGHT_OFF;
        }

        xQueueSend(g_nightlight_queue, &nightlight_event, 0);
        return;
    }

    // Check for multiple long presses to trigger factory reset
    static touchpad_button_event_t s_last_event_gpio[TOUCHPAD_BUTTON_RESET_NUM] = {0};
    if (event == TOUCHPAD_BUTTON_EVT_ON_LONGPRESS) {
        memmove(s_last_event_gpio, s_last_event_gpio + 1, sizeof(s_last_event_gpio) - sizeof(s_last_event_gpio[0]));
        s_last_event_gpio[TOUCHPAD_BUTTON_RESET_NUM - 1] = gpio;
    } else {
        memset(s_last_event_gpio, 0, sizeof(s_last_event_gpio));
    }

    int duplicate = 0;

    for(int i = 0; i < TOUCHPAD_BUTTON_RESET_NUM - 1 && !duplicate; i++) {
        for(int j = i + 1; j < TOUCHPAD_BUTTON_RESET_NUM; j++) {
            if(s_last_event_gpio[i] == s_last_event_gpio[j]) {
                duplicate = 1;
                break;
            }
        }
    }

    if(!duplicate) {
        buzzer_play_beep(BEEP_WARNING);
        light_indicator_blink_rgb(255, 0, 0, 10000);

        storage_erase(STORAGE_NAMESPACE);
        wireless_control_homekit_reset();
        return;
    }

    switch (event) {
    case TOUCHPAD_BUTTON_EVT_ON_PRESS:
        ESP_LOGI(TAG, "Touch Button[%d] Press", gpio);
        buzzer_play_beep(BEEP_TIP);
        light_indicator_blink_rgb(0, 0, 255, 500);

        switch (gpio) {
        case GPIO_TOUCH_CENTER: {
            bool on = false;
            light_bar_get_on(&on);
            light_bar_set_on(!on);
            break;
        }
        case GPIO_TOUCH_TOP_LEFT: {
            uint8_t brightness = 0;
            light_bar_get_brightness(&brightness);
            light_bar_set_brightness(MIN(brightness + 20, 100));
            break;
        }
        case GPIO_TOUCH_TOP_RIGHT: {
            uint8_t brightness = 0;
            light_bar_get_brightness(&brightness);
            light_bar_set_brightness(MAX(brightness - 20, 5));
            break;
        }
        case GPIO_TOUCH_BOOTOM_LEFT: {
            uint8_t temperature = 0;
            light_bar_get_temperature(&temperature);
            light_bar_set_temperature(MIN(temperature += 20, 100));
            break;
        }
        case GPIO_TOUCH_BOOTOM_RIGHT: {
            uint8_t temperature = 0;
            light_bar_get_temperature(&temperature);
            light_bar_set_temperature(MAX(temperature - 20, 0));
            break;
        }

        case GPIO_TOUCH_CENTER_LEFT: {
            vTaskDelay(500 / portTICK_PERIOD_MS);
            static buzzer_song_t s_buzzer_song = SONG_CASTLE_IN_THE_SKY;
            buzzer_play_song(s_buzzer_song, PLAY_MODE_REPEAT_ONE);
            s_buzzer_song = (s_buzzer_song + 1) % SONG_NUM_MAX;
            break;
        }

        case GPIO_TOUCH_CENTER_RIGHT: {
            light_mode_t mode = LIGHT_MODE_NONE;
            light_get_mode(&mode);

            mode++;

            if (mode <= LIGHT_MODE_EFFECT || mode >= LIGHT_MODE_MAX) {
                mode = LIGHT_MODE_EFFECT + 1;
            }

            light_set_mode(mode);
        }
        default:
            break;
        }

        break;

    case TOUCHPAD_BUTTON_EVT_ON_RELEASE:
        ESP_LOGI(TAG, "Touch Button[%d] Release", gpio);
        break;

    case TOUCHPAD_BUTTON_EVT_ON_LONGPRESS:
        ESP_LOGI(TAG, "Touch Button[%d] LongPress", gpio);
        buzzer_play_beep(BEEP_CONFIRM);
        light_indicator_blink_rgb(255, 255, 0, 500);
        switch (gpio) {
        case GPIO_TOUCH_CENTER_LEFT: {
            buzzer_pause_song(true);
            break;
        }

        case GPIO_TOUCH_CENTER_RIGHT: {
            light_ring_set_on(false);
            break;
        }

        case GPIO_TOUCH_CENTER: {
            bool on = false;
            light_ring_get_on(&on);
            light_ring_set_on(!on);
            break;
        }
        case GPIO_TOUCH_TOP_LEFT:
            light_bar_set_brightness(100);
            break;
        case GPIO_TOUCH_TOP_RIGHT:
            light_bar_set_brightness(5);
            break;
        case GPIO_TOUCH_BOOTOM_LEFT:
            light_bar_set_temperature(100);
            break;
        case GPIO_TOUCH_BOOTOM_RIGHT:
            light_bar_set_temperature(0);
            break;
        default:
            break;
        }

        break;
    default:
        ESP_LOGW(TAG, "Unknown touch event: %d", event);
        break;
    }
}

static void touch_init()
{
    touchpad_button_config_t button_config = TOUCHPAD_BUTTON_CONFIG_DEFAULT();
    button_config.longpress_ms = 1000;
    touchpad_button_init(&button_config);
    gpio_num_t touchpad_button_gpio[] = {
        GPIO_TOUCH_TOP_LEFT,
        GPIO_TOUCH_TOP_RIGHT,
        GPIO_TOUCH_BOOTOM_LEFT,
        GPIO_TOUCH_BOOTOM_RIGHT,
        GPIO_TOUCH_CENTER_LEFT,
        GPIO_TOUCH_CENTER_RIGHT,
    };

    for (int i = 0; i < sizeof(touchpad_button_gpio) / sizeof(touchpad_button_gpio[0]); i++) {
        ESP_LOGI(TAG, "Touch Button[%d] Create", touchpad_button_gpio[i]);
        touchpad_button_create(touchpad_button_gpio[i], 0.3, touchpad_button_cb);
    }

    touchpad_button_create(GPIO_TOUCH_CENTER, 0.1, touchpad_button_cb);
}

static void speech_init()
{
    speech_mic_config_t mic_config = SPEECH_MIC_CONFIG_DEFAULT();
    mic_config.mic_gpio.i2s_bclk = GPIO_MIC_CLK;
    mic_config.mic_gpio.i2s_ws   = GPIO_MIC_WS;
    mic_config.mic_gpio.i2s_din  = GPIO_MIC_SD;
    speech_mic_init(&mic_config);
    speech_recognition_init();

    esp_mn_commands_clear();

    for (int i = 0; i < COMMANDS_ID_MAX; i++) {
        for (int j = 0; j < sizeof(g_commands[i].voice) / sizeof(g_commands[i].voice[0]); j++) {
            if (g_commands[i].voice[j] == NULL) {
                break;
            }
            esp_mn_commands_add(g_commands[i].id, (char *)g_commands[i].voice[j]);
        }
    }

    esp_mn_commands_update();
    xTaskCreate(voice_control_task, "voice_control_task", 1024 * 4, NULL, 15, NULL);
}

static void wifi_ap_dns_redirect_timer_cb(TimerHandle_t xTimer)
{
    wifi_ap_dns_redirect_enable(false);
    xTimerDelete(xTimer, 0);
}

/* Event handler for catching system events */
static void wifi_event_handler(void *arg, esp_event_base_t event_base,
                               int32_t event_id, void *event_data)
{
    static uint32_t s_wifi_reconnect_count = 0;
    switch (event_id) {
    case IP_EVENT_STA_GOT_IP: {
        light_indicator_blink_rgb(0, 255, 0, 3000);

#if STA_CONNECTED_CLOSE_SOFTAP
        /**
         * @brief close the AP mode
         */
        esp_wifi_set_mode(WIFI_MODE_STA);
#endif
        break;

    }

    case WIFI_EVENT_STA_DISCONNECTED: {
        if (++s_wifi_reconnect_count >= 5) {
            ESP_LOGW(TAG, "wifi reconnect count: %d, wifi reconnect disable", s_wifi_reconnect_count);
            s_wifi_reconnect_count = 0;
            wifi_sta_reconnect(false);

            light_indicator_blink_rgb(255, 0, 0, 10000);

#if STA_CONNECTED_CLOSE_SOFTAP
            esp_wifi_set_mode(WIFI_MODE_APSTA);
#endif
        }
        break;
    }

    case WIFI_EVENT_STA_CONNECTED: {
        s_wifi_reconnect_count = 0;
        break;
    }

    case WIFI_EVENT_AP_STACONNECTED: {
        wifi_event_ap_staconnected_t *event = (wifi_event_ap_staconnected_t *) event_data;
        ESP_LOGI(TAG, "station "MACSTR" join, AID=%d", MAC2STR(event->mac), event->aid);
        wifi_ap_dns_redirect_enable(true);
        TimerHandle_t timer = xTimerCreate("wifi_ap_dns_redirect", 10000 / portTICK_PERIOD_MS, pdFALSE, NULL, wifi_ap_dns_redirect_timer_cb);
        xTimerStart(timer, 0);

        if (g_snowflake_config.ble_hid_enable) {
            ESP_LOGW(TAG, "ble_hid_device_deinit");
            ble_hid_device_deinit();
        }
        break;
        }
    case WIFI_EVENT_AP_STADISCONNECTED:
        wifi_event_ap_stadisconnected_t* event = (wifi_event_ap_stadisconnected_t*) event_data;
        ESP_LOGI(TAG, "station "MACSTR" leave, AID=%d", MAC2STR(event->mac), event->aid);
        if (g_snowflake_config.ble_hid_enable) {
            ble_hid_device_init(g_snowflake_config.device_name);
        }
        break;
    default:
        break;
    }
}

void app_main()
{
    storage_init();
    storage_get(STORAGE_NAMESPACE, &g_snowflake_config, sizeof(snowflake_config_t));

    light_init();

    buzzer_config_t buzzer_config = BUZZER_CONFIG_DEFAULT();
    buzzer_config.gpio_num = GPIO_BEEP;
    buzzer_init(&buzzer_config);
    buzzer_play_beep(BEEP_STARTUP);

    touch_init();
    speech_init();

    if (g_snowflake_config.ble_hid_enable) {
        ble_hid_device_init(g_snowflake_config.device_name);
    }

    wifi_init();
    if (strlen(g_snowflake_config.router_ssid)) {
        wifi_sta_set_config(g_snowflake_config.router_ssid, g_snowflake_config.router_password, 0);
    }

    sntp_start();

    wifi_ap_set_config(g_snowflake_config.device_name, NULL);
    wifi_ap_nat_enable(true); 
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL));

    wireless_control_homekit_start(g_snowflake_config.device_name);
    wireless_control_webserver_start(g_snowflake_config.device_name);
    // wireless_control_bemfa_start("snowflake002", "752be81e81884d6fa4b18c5417aa47d8");

    g_nightlight_queue = xQueueCreate(3, sizeof(nightlight_event_t));
    xTaskCreate(nightlight_task, "nightlight", 1024 * 6, NULL, 10, NULL);
}
