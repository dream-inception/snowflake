#include <string.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include "freertos/timers.h"

#include <esp_log.h>

#include "lwip/inet.h"
#include "lwip/netdb.h"
#include "lwip/sockets.h"
#include "esp_mac.h"

#include <esp_now.h>

#include "esp_radar.h"
#include "csi_detect.h"

static struct {
    uint8_t frame_control[2];
    uint16_t duration;
    uint8_t destination_address[6];
    uint8_t source_address[6];
    uint8_t broadcast_address[6];
    uint16_t sequence_control;
} __attribute__((packed)) g_null_data = {
    .frame_control       = {0x48, 0x01},
    .duration            = 0x0000,
    .destination_address = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    .source_address      = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    .broadcast_address   = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF},
    .sequence_control    = 0x0000,
};

static const char *TAG = "csi_detect";
static TimerHandle_t g_send_null_data_timerhandle = NULL;
static float g_move_sensitivity = 0.2;

static void send_null_data_timercb(TimerHandle_t timer)
{
    esp_err_t ret = esp_wifi_80211_tx(WIFI_IF_STA, &g_null_data, sizeof(g_null_data), true);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "esp_wifi_80211_tx, %s", esp_err_to_name(ret));
    }
}

/* Event handler for catching system events */
static void wifi_event_handler(void *arg, esp_event_base_t event_base,
                               int32_t event_id, void *event_data)
{
    switch (event_id) {
    case IP_EVENT_STA_GOT_IP: {
        uint8_t sta_mac[6]               = {0};
        wifi_ap_record_t ap_info         = {0};

        ESP_ERROR_CHECK(esp_wifi_get_mac(WIFI_IF_STA, sta_mac));
        ESP_ERROR_CHECK(esp_wifi_sta_get_ap_info(&ap_info));

        memcpy(g_null_data.destination_address, ap_info.bssid, 6);
        memcpy(g_null_data.broadcast_address, ap_info.bssid, 6);
        memcpy(g_null_data.source_address, sta_mac, 6);

        xTimerStart(g_send_null_data_timerhandle, portMAX_DELAY);
        break;
    }

    case WIFI_EVENT_STA_DISCONNECTED: {
        xTimerStop(g_send_null_data_timerhandle, portMAX_DELAY);
        break;
    }

    default:
        break;
    }
}

static void wifi_radar_cb(const wifi_radar_info_t *info, void *ctx)
{
    #define  HUMAN_DETECT_BUFF_MAX_SIZE     25
    #define  BUFF_MAX_SIZE                  5
    #define  BUFF_OUTLIERS_NUM              2
    #define  MOVE_THRESHOLD_MIN             0.0001
    #define  MOVE_THRESHOLD_MAX             0.01

    static float *s_buff_jitter  = NULL;
    static uint32_t s_buff_count = 0;
    uint32_t move_count          = 0;
    int move_status              = CSI_DETECT_STATUS_INVALID;

    if (!s_buff_jitter) {
        s_buff_jitter = calloc(HUMAN_DETECT_BUFF_MAX_SIZE, sizeof(float));
    }

    s_buff_jitter[s_buff_count % HUMAN_DETECT_BUFF_MAX_SIZE] = info->waveform_jitter;
    s_buff_count++;

    if (s_buff_count < HUMAN_DETECT_BUFF_MAX_SIZE) {
        return;
    }

    extern float median(const float *a, size_t len);
    float jitter_midean  = median(s_buff_jitter, HUMAN_DETECT_BUFF_MAX_SIZE);

    // float move_threshold = MAX(MOVE_THRESHOLD_MIN, jitter_midean);
    // move_threshold = move_threshold / g_move_sensitivity;
    // move_threshold = MIN(move_threshold, MOVE_THRESHOLD_MAX);
    float move_threshold = jitter_midean / 0.25;

    for (int i = 0; i < BUFF_MAX_SIZE; i++) {
        uint32_t index = (s_buff_count - i - 1) % HUMAN_DETECT_BUFF_MAX_SIZE;
        if (s_buff_jitter[index] > move_threshold) {
            move_count++;
        }
    }

    if (move_count >= BUFF_OUTLIERS_NUM) {
        move_status = CSI_DETECT_STATUS_YES;
    } else {
        move_status = CSI_DETECT_STATUS_NO;
    }

    ESP_LOGW(TAG, "move_count: %d, move_threshold: %f, jitter_midean: %f, value: %f", 
                move_count, move_threshold, jitter_midean, info->waveform_jitter);

    csi_detect_cb_t func_cb = (csi_detect_cb_t)ctx;
    if (func_cb) {
        func_cb(move_status);
    }
}
static bool s_cis_detect_started_flag = false;

esp_err_t csi_detect_start(const csi_detect_config_t *config)
{
    if (s_cis_detect_started_flag) {
        return ESP_ERR_INVALID_STATE;
    }

    s_cis_detect_started_flag = true;

    g_move_sensitivity = config->sensitivity;

    esp_radar_init();

    uint8_t sta_mac[6] = {0};
    ESP_ERROR_CHECK(esp_wifi_get_mac(WIFI_IF_STA, sta_mac));
    wifi_radar_config_t radar_config = WIFI_RADAR_CONFIG_DEFAULT();
    radar_config.wifi_radar_cb     = wifi_radar_cb;
    radar_config.wifi_radar_cb_ctx = config->func_cb;
    radar_config.csi_config.dump_ack_en = true;
    radar_config.csi_recv_interval = config->interval / 25;
    radar_config.csi_handle_time = config->interval;
    memset(radar_config.filter_mac, 0, sizeof(radar_config.filter_mac));
    memcpy(radar_config.filter_dmac, sta_mac, sizeof(radar_config.filter_dmac));
    esp_radar_set_config(&radar_config);

    esp_radar_start();
    esp_log_level_set("esp_radar", ESP_LOG_WARN);

    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));
    ESP_ERROR_CHECK(esp_wifi_config_80211_tx_rate(WIFI_IF_STA, WIFI_PHY_RATE_6M));
    g_send_null_data_timerhandle = xTimerCreate("send_null_data", pdMS_TO_TICKS(radar_config.csi_recv_interval), pdTRUE, NULL, send_null_data_timercb);

    wifi_ap_record_t ap_info = {0};
    if (esp_wifi_sta_get_ap_info(&ap_info) == ESP_OK) {
        ESP_LOGW(TAG, "wifi_ap_record_t, ssid: %s, bssid: "MACSTR, ap_info.ssid, MAC2STR(ap_info.bssid));
        wifi_event_handler(NULL, IP_EVENT, IP_EVENT_STA_GOT_IP, NULL);
    }

    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, &wifi_event_handler, NULL));

    return ESP_OK;
}

esp_err_t csi_detect_stop()
{
    if (!s_cis_detect_started_flag) {
        return ESP_ERR_INVALID_STATE;
    }

    s_cis_detect_started_flag = false;

    esp_radar_stop();
    esp_radar_deinit();

    ESP_ERROR_CHECK(esp_event_handler_unregister(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler));
    ESP_ERROR_CHECK(esp_event_handler_unregister(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, &wifi_event_handler));

    xTimerStop(g_send_null_data_timerhandle, portMAX_DELAY);
    xTimerDelete(g_send_null_data_timerhandle, portMAX_DELAY);
    g_send_null_data_timerhandle = NULL;

    return ESP_OK;
}

bool csi_detect_is_started()
{
    return s_cis_detect_started_flag;
}
