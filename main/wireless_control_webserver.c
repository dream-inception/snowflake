/* HTTP Restful API Server

   This example code is in the Public Domain (or CC0 licensed, at your option.)

   Unless required by applicable law or agreed to in writing, this
   software is distributed on an "AS IS" BASIS, WITHOUT WARRANTIES OR
   CONDITIONS OF ANY KIND, either express or implied.
*/
#include <string.h>
#include <fcntl.h>
#include "esp_http_server.h"
#include "esp_netif.h"
#include "esp_system.h"
#include "esp_log.h"
#include "esp_spiffs.h"
#include "esp_wifi.h"

#include "esp_mac.h"
#include "esp_random.h"

#include "esp_vfs.h"
#include "cJSON.h"

#include "mdns.h"
#include "lwip/apps/netbiosns.h"

#include "storage.h"
#include "light_driver.h"
#include "wifi.h"
#include "ble_hid_device.h"
#include "csi_detect.h"

#include "hap.h"

static const char *TAG = "wireless_control_webserver";

#define FILE_PATH_MAX (ESP_VFS_PATH_MAX + 128)
#define SCRATCH_BUFSIZE (10240)

typedef struct rest_server_context {
    char base_path[ESP_VFS_PATH_MAX + 1];
    char scratch[SCRATCH_BUFSIZE];
} rest_server_context_t;

#define CHECK_FILE_EXTENSION(filename, ext) (strcasecmp(&filename[strlen(filename) - strlen(ext)], ext) == 0)

/* Set HTTP response content type according to file extension */
static esp_err_t set_content_type_from_file(httpd_req_t *req, const char *filepath)
{
    const char *type = "text/plain";

    if (CHECK_FILE_EXTENSION(filepath, ".html")) {
        type = "text/html";
    } else if (CHECK_FILE_EXTENSION(filepath, ".js")) {
        type = "application/javascript";
    } else if (CHECK_FILE_EXTENSION(filepath, ".css")) {
        type = "text/css";
    } else if (CHECK_FILE_EXTENSION(filepath, ".png")) {
        type = "image/png";
    } else if (CHECK_FILE_EXTENSION(filepath, ".ico")) {
        type = "image/x-icon";
    } else if (CHECK_FILE_EXTENSION(filepath, ".svg")) {
        type = "text/xml";
    }

    return httpd_resp_set_type(req, type);
}

/* Send HTTP response with the contents of the requested file */
static esp_err_t rest_common_get_handler(httpd_req_t *req)
{
    ESP_LOGW(TAG, "[%s, %d]: uri: %s", __func__, __LINE__, req->uri);

    char filepath[FILE_PATH_MAX];
    rest_server_context_t *rest_context = (rest_server_context_t *)req->user_ctx;

    strlcpy(filepath, rest_context->base_path, sizeof(filepath));
    strlcat(filepath, req->uri, sizeof(filepath));

    int fd = open(filepath, O_RDONLY, 0);

    if (fd == -1) {
        ESP_LOGD(TAG, "[%s, %d] filepath: %s", __func__, __LINE__, filepath);

        const char *scratch = "index.html";
        sprintf(filepath, "%s/%s", rest_context->base_path, scratch);

        fd = open(filepath, O_RDONLY, 0);
    }

    if (fd == -1) {
        ESP_LOGE(TAG, "Failed to open file : %s", filepath);
        /* Respond with 500 Internal Server Error */
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Failed to read existing file");
        return ESP_FAIL;
    }

    set_content_type_from_file(req, filepath);

    char *chunk = rest_context->scratch;
    ssize_t read_bytes;

    do {
        /* Read file in chunks into the scratch buffer */
        read_bytes = read(fd, chunk, SCRATCH_BUFSIZE);

        if (read_bytes == -1) {
            ESP_LOGE(TAG, "Failed to read file : %s", filepath);
        } else if (read_bytes > 0) {
            /* Send the buffer contents as HTTP response chunk */
            if (httpd_resp_send_chunk(req, chunk, read_bytes) != ESP_OK) {
                close(fd);
                ESP_LOGE(TAG, "File sending failed!");
                /* Abort sending file */
                httpd_resp_sendstr_chunk(req, NULL);
                /* Respond with 500 Internal Server Error */
                httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Failed to send file");
                return ESP_FAIL;
            }
        }
    } while (read_bytes > 0);

    /* Close file after sending complete */
    close(fd);

    ESP_LOGD(TAG, "File sending complete");
    /* Respond with an empty chunk to signal HTTP response completion */
    httpd_resp_send_chunk(req, NULL, 0);
    return ESP_OK;
}

static esp_err_t get_status_handler(httpd_req_t *req)
{
    cJSON *root = cJSON_CreateObject();
    cJSON_AddNumberToObject(root, "wifi", wifi_sta_is_connected());
    cJSON_AddNumberToObject(root, "ble", ble_hid_is_connected());
    cJSON_AddNumberToObject(root, "homekit", hap_get_paired_controller_count()? 1: 0);
    cJSON_AddNumberToObject(root, "csi", csi_detect_is_started());

    ESP_LOGW(TAG, "homekit: %d", hap_get_paired_controller_count());

    char ssid[32] = {0};
    char password[64] = {0};
    extern esp_err_t snowflake_get_router(char *ssid, char *password);
    snowflake_get_router(ssid, password);

    if (strlen(ssid) > 0 && strlen(password) > 0) {
        cJSON_AddStringToObject(root, "ssid", ssid);
        cJSON_AddStringToObject(root, "password", password);
    }

    char *resp_data = cJSON_Print(root);
    httpd_resp_sendstr(req, resp_data);
    free(resp_data);
    cJSON_Delete(root);

    return ESP_OK;
}

static esp_err_t page_switch_handler(httpd_req_t *req)
{
    esp_err_t ret = ESP_OK;
    int total_len = req->content_len;
    int cur_len = 0;
    char *buf = ((rest_server_context_t *)(req->user_ctx))->scratch;
    int received = 0;

    if (total_len >= SCRATCH_BUFSIZE) {
        /* Respond with 500 Internal Server Error */
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "content too long");
        ret = ESP_FAIL;
        goto RESP_DATA;
    }

    while (cur_len < total_len) {
        received = httpd_req_recv(req, buf + cur_len, total_len);

        if (received <= 0) {
            /* Respond with 500 Internal Server Error */
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Failed to post control value");
            ret = ESP_FAIL;
            goto RESP_DATA;
        }

        cur_len += received;
    }

    buf[total_len] = '\0';

    ESP_LOGI(TAG, "command: %s", buf);

    cJSON *root = cJSON_Parse(buf);
    char *page = cJSON_GetObjectItem(root, "page")->valuestring;

    if (strcasecmp(page, "white-settings") == 0) {
        // light_set_mode(LIGHT_MODE_BAR);
    } else if (strcasecmp(page, "color-settings") == 0) {
        // light_set_mode(LIGHT_MODE_RING);
    } else {
        ESP_LOGI(TAG, "page: %s", page);
    }

    cJSON_Delete(root);

RESP_DATA:

    char *resp_data = NULL;
    asprintf(&resp_data, "{\"errno\":%d, \"err_msg\":\"success\"}", ESP_OK);
    ESP_LOGI(TAG, "resp_data: %s", resp_data);
    httpd_resp_sendstr(req, resp_data);
    free(resp_data);

    return ret;
}

static esp_err_t nightlight_config_handler(httpd_req_t *req)
{
    esp_err_t ret = ESP_OK;
    int total_len = req->content_len;
    int cur_len = 0;
    char *buf = ((rest_server_context_t *)(req->user_ctx))->scratch;
    int received = 0;

    if (total_len >= SCRATCH_BUFSIZE) {
        /* Respond with 500 Internal Server Error */
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "content too long");
        ret = ESP_FAIL;
        goto RESP_DATA;
    }

    while (cur_len < total_len) {
        received = httpd_req_recv(req, buf + cur_len, total_len);

        if (received <= 0) {
            /* Respond with 500 Internal Server Error */
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Failed to post control value");
            ret = ESP_FAIL;
            goto RESP_DATA;
        }

        cur_len += received;
    }

    buf[total_len] = '\0';

    ESP_LOGI(TAG, "command: %s", buf);

    cJSON *root = cJSON_Parse(buf);

    // {sleep: "00:00", wake: "06:00"}
    char *sleep = cJSON_GetObjectItem(root, "sleep")->valuestring;
    char *wake  = cJSON_GetObjectItem(root, "wake")->valuestring;
    int csi = cJSON_GetObjectItem(root, "csi")->valueint;

    extern esp_err_t snowflake_set_nightlight(time_t sleep_time, time_t wake_time, bool csi_detect_enable);
    struct tm sleep_tm = {0};
    struct tm wake_tm = {0};

    strptime(sleep, "%H:%M", &sleep_tm);
    strptime(wake, "%H:%M", &wake_tm);

    time_t sleep_time = mktime(&sleep_tm);
    time_t wake_time = mktime(&wake_tm);

    snowflake_set_nightlight(sleep_time, wake_time, csi);

    cJSON_Delete(root);

RESP_DATA:

    char *resp_data = NULL;
    asprintf(&resp_data, "{\"errno\":%d, \"err_msg\":\"success\"}", ret);
    ESP_LOGI(TAG, "resp_data: %s", resp_data);
    httpd_resp_sendstr(req, resp_data);
    free(resp_data);

    return ret;
}

static esp_err_t network_config_handler(httpd_req_t *req)
{
    esp_err_t ret = ESP_OK;
    int total_len = req->content_len;
    int cur_len = 0;
    char *buf = ((rest_server_context_t *)(req->user_ctx))->scratch;
    int received = 0;

    if (total_len >= SCRATCH_BUFSIZE) {
        /* Respond with 500 Internal Server Error */
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "content too long");
        ret = ESP_FAIL;
        goto RESP_DATA;
    }

    while (cur_len < total_len) {
        received = httpd_req_recv(req, buf + cur_len, total_len);

        if (received <= 0) {
            /* Respond with 500 Internal Server Error */
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Failed to post control value");
            ret = ESP_FAIL;
            goto RESP_DATA;
        }

        cur_len += received;
    }

    buf[total_len] = '\0';

    ESP_LOGI(TAG, "command: %s", buf);

    cJSON *root = cJSON_Parse(buf);
    char *ssid = cJSON_GetObjectItem(root, "ssid")->valuestring;
    char *password = cJSON_GetObjectItem(root, "password")->valuestring;
    ESP_LOGI(TAG, "ssid: %s, password: %s", ssid, password);

    wifi_sta_set_config(ssid, password, 0);

    extern esp_err_t snowfloake_set_router(const char *ssid, const char *password);
    snowfloake_set_router(ssid, password);


    cJSON_Delete(root);

RESP_DATA:

    char *resp_data = NULL;
    asprintf(&resp_data, "{\"errno\":%d, \"err_msg\":\"success\"}", ret);
    ESP_LOGI(TAG, "resp_data: %s", resp_data);
    httpd_resp_sendstr(req, resp_data);
    free(resp_data);

    return ret;
}

static esp_err_t light_bar_settings_handler(httpd_req_t *req)
{
    esp_err_t ret = ESP_OK;
    int total_len = req->content_len;
    int cur_len = 0;
    char *buf = ((rest_server_context_t *)(req->user_ctx))->scratch;
    int received = 0;

    if (total_len >= SCRATCH_BUFSIZE) {
        /* Respond with 500 Internal Server Error */
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "content too long");
        ret = ESP_FAIL;
        goto RESP_DATA;
    }

    while (cur_len < total_len) {
        received = httpd_req_recv(req, buf + cur_len, total_len);

        if (received <= 0) {
            /* Respond with 500 Internal Server Error */
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Failed to post control value");
            ret = ESP_FAIL;
            goto RESP_DATA;
        }

        cur_len += received;
    }

    buf[total_len] = '\0';

    cJSON *root = cJSON_Parse(buf);
    uint8_t brightness = cJSON_GetObjectItem(root, "brightness")->valueint;
    uint8_t color_temp = (cJSON_GetObjectItem(root, "colorTemp")->valueint  - 2000)  * 100 / (6500 - 2000);
    uint8_t on = cJSON_GetObjectItem(root, "on")->valueint;

    ESP_LOGI(TAG, "brightness: %d, color_temp: %d, on: %d", brightness, color_temp, on);

    if (on) {
        light_bar_set_cwt(brightness, color_temp, 0);
    } else {
        light_bar_set_on(false);
    }

    cJSON_Delete(root);

RESP_DATA:

    char *resp_data = NULL;
    asprintf(&resp_data, "{\"errno\":%d, \"err_msg\":\"success\"}", ret);
    ESP_LOGI(TAG, "resp_data: %s", resp_data);
    httpd_resp_sendstr(req, resp_data);
    free(resp_data);

    return ret;
}

static esp_err_t light_ring_settings_handler(httpd_req_t *req)
{
    esp_err_t ret = ESP_OK;
    int total_len = req->content_len;
    int cur_len = 0;
    char *buf = ((rest_server_context_t *)(req->user_ctx))->scratch;
    int received = 0;

    if (total_len >= SCRATCH_BUFSIZE) {
        /* Respond with 500 Internal Server Error */
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "content too long");
        ret = ESP_FAIL;
        goto RESP_DATA;
    }

    while (cur_len < total_len) {
        received = httpd_req_recv(req, buf + cur_len, total_len);

        if (received <= 0) {
            /* Respond with 500 Internal Server Error */
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Failed to post control value");
            ret = ESP_FAIL;
            goto RESP_DATA;
        }

        cur_len += received;
    }

    buf[total_len] = '\0';

    ESP_LOGI(TAG, "command: %s", buf);

    cJSON *root = cJSON_Parse(buf);
    uint16_t hue = cJSON_GetObjectItem(root, "hue")->valueint;
    uint8_t saturation = cJSON_GetObjectItem(root, "saturation")->valueint;
    uint8_t value = cJSON_GetObjectItem(root, "value")->valueint;

    light_ring_set_hsv(hue, saturation, value);

    cJSON_Delete(root);

RESP_DATA:
    char *resp_data = NULL;
    asprintf(&resp_data, "{\"errno\":%d, \"err_msg\":\"success\"}", ret);
    ESP_LOGI(TAG, "resp_data: %s", resp_data);
    httpd_resp_sendstr(req, resp_data);
    free(resp_data);

    return ret;
}

static esp_err_t scene_selection_handler(httpd_req_t *req)
{
    esp_err_t ret = ESP_OK;
    int total_len = req->content_len;
    int cur_len = 0;
    char *buf = ((rest_server_context_t *)(req->user_ctx))->scratch;
    int received = 0;

    if (total_len >= SCRATCH_BUFSIZE) {
        /* Respond with 500 Internal Server Error */
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "content too long");
        ret = ESP_FAIL;
        goto RESP_DATA;
    }

    while (cur_len < total_len) {
        received = httpd_req_recv(req, buf + cur_len, total_len);

        if (received <= 0) {
            /* Respond with 500 Internal Server Error */
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Failed to post control value");
            ret = ESP_FAIL;
            goto RESP_DATA;
        }

        cur_len += received;
    }

    buf[total_len] = '\0';

    ESP_LOGI(TAG, "command: %s", buf);

    cJSON *root = cJSON_Parse(buf);

    char *scene = cJSON_GetObjectItem(root, "scene")->valuestring;

    if (strcasecmp(scene, "rainbow") == 0) {
        light_set_mode(LIGHT_MODE_RAINBOW_SPIN);
    } else if (strcasecmp(scene, "chase") == 0) {
        light_set_mode(LIGHT_MODE_BIDIRECTIONAL_CHASE);
    } else if (strcasecmp(scene, "arrow") == 0) {
        light_set_mode(LIGHT_MODE_ROTATING_ARROW);
    } else if (strcasecmp(scene, "ring-wave") == 0) {
        light_set_mode(LIGHT_MODE_RING_WAVE);
    } else if (strcasecmp(scene, "breath-ring") == 0) {
        light_set_mode(LIGHT_MODE_BREATHING_RING);
    } else if (strcasecmp(scene, "radar-scan") == 0) {
        light_set_mode(LIGHT_MODE_RADAR_SCAN);
    } else if (strcasecmp(scene, "three-light-chase") == 0) {
        light_set_mode(LIGHT_MODE_THREE_LIGHT_CHASE);
    } else if (strcasecmp(scene, "breath-flash") == 0) {
        light_set_mode(LIGHT_MODE_BREATHING);
    } else if (strcasecmp(scene, "clock-sim") == 0) {
        // light_set_mode(LIGHT_MODE_CLOCK_SIMULATION);
    } else if (strcasecmp(scene, "music-beat") == 0) {
        light_set_mode(LIGHT_MODE_AUDIO_RESPONSIVE);
    } else {
        ESP_LOGI(TAG, "scene: %s", scene);
    }

    cJSON_Delete(root);

RESP_DATA:

    char *resp_data = NULL;
    asprintf(&resp_data, "{\"errno\":%d, \"err_msg\":\"success\"}", ret);
    ESP_LOGI(TAG, "resp_data: %s", resp_data);
    httpd_resp_sendstr(req, resp_data);
    free(resp_data);

    return ret;
}

#include <hap_platform_httpd.h>


esp_err_t web_server_start(const char *base_path)
{
    rest_server_context_t *rest_context = calloc(1, sizeof(rest_server_context_t));
    strlcpy(rest_context->base_path, base_path, sizeof(rest_context->base_path));

    esp_err_t ret = ESP_OK;
    httpd_handle_t *server = hap_platform_httpd_get_handle();

    if (server == NULL || *server == NULL) {    
        httpd_config_t config = HTTPD_DEFAULT_CONFIG();
        config.recv_wait_timeout  = 30;
        config.uri_match_fn = httpd_uri_match_wildcard;

        ESP_LOGI(TAG, "Starting HTTP *Server");
        server = calloc(1, sizeof(httpd_handle_t));
        ret = httpd_start(server, &config);

        /* URI handler for getting web *server files */
        httpd_uri_t common_get_uri = {
            .uri = "/*",
            .method = HTTP_GET,
            .handler = rest_common_get_handler,
            .user_ctx = rest_context
        };
        httpd_register_uri_handler(*server, &common_get_uri);
    } else {
        /**
         * @brief Compatible with homekit, register the following URI
         */
        const char *page[] = {
            "/",
            "/style.css",
            "/script.js",
            "/iro/iro.min.js",
            "/css/all.min.css",
            "/webfonts/fa-solid-900.woff2",
            "/favicon.ico", // For favicon

            "/hotspot-detect.html", // For captive portal detection on iOS
        };
        /* URI handler for getting web *server files */
        httpd_uri_t common_get_test_uri = {
            .uri = "/",
            .method = HTTP_GET,
            .handler = rest_common_get_handler,
            .user_ctx = rest_context
        };

        for (int i = 0; i < sizeof(page) / sizeof(page[0]); i++) {
            common_get_test_uri.uri = page[i];
            httpd_register_uri_handler(*server, &common_get_test_uri);
        }
    }


    /* URI handler for fetching system info */
    httpd_uri_t get_status_uri = {
        .uri = "/device-status",
        .method = HTTP_GET,
        .handler = get_status_handler,
        .user_ctx = rest_context
    };

    httpd_register_uri_handler(*server, &get_status_uri);


    /* URI handler for fetching system info */
    httpd_uri_t network_config_uri = {
        .uri = "/network-config",
        .method = HTTP_POST,
        .handler = network_config_handler,
        .user_ctx = rest_context
    };

    httpd_register_uri_handler(*server, &network_config_uri);

    httpd_uri_t light_bar_settings_uri = {
        .uri = "/white-settings",
        .method = HTTP_POST,
        .handler = light_bar_settings_handler,
        .user_ctx = rest_context
    };

    httpd_register_uri_handler(*server, &light_bar_settings_uri);

    httpd_uri_t light_ring_settings_uri = {
        .uri = "/color-settings",
        .method = HTTP_POST,
        .handler = light_ring_settings_handler,
        .user_ctx = rest_context
    };
    httpd_register_uri_handler(*server, &light_ring_settings_uri);

    httpd_uri_t scene_selection_uri = {
        .uri = "/scene-selection",
        .method = HTTP_POST,
        .handler = scene_selection_handler,
        .user_ctx = rest_context
    };
    httpd_register_uri_handler(*server, &scene_selection_uri);

    httpd_uri_t nightlight_config_uri = {
        .uri = "/nightlight-config",
        .method = HTTP_POST,
        .handler = nightlight_config_handler,
        .user_ctx = rest_context
    };
    httpd_register_uri_handler(*server, &nightlight_config_uri);

    httpd_uri_t page_switch_uri = {
        .uri = "/page-switch",
        .method = HTTP_POST,
        .handler = page_switch_handler,
        .user_ctx = rest_context
    };
    httpd_register_uri_handler(*server, &page_switch_uri);

    return ret;
}

static esp_err_t app_init_fs(void)
{
    esp_vfs_spiffs_conf_t conf = {
        .base_path = "/www",
        .partition_label = "www",
        .max_files = 5,
        .format_if_mount_failed = false
    };
    esp_err_t ret = esp_vfs_spiffs_register(&conf);

    if (ret != ESP_OK) {
        if (ret == ESP_FAIL) {
            ESP_LOGE(TAG, "Failed to mount or format filesystem");
        } else if (ret == ESP_ERR_NOT_FOUND) {
            ESP_LOGE(TAG, "Failed to find SPIFFS partition");
        } else {
            ESP_LOGE(TAG, "Failed to initialize SPIFFS (%s)", esp_err_to_name(ret));
        }
        return ESP_FAIL;
    }

    size_t total = 0, used = 0;
    ret = esp_spiffs_info("www", &total, &used);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to get SPIFFS partition information (%s)", esp_err_to_name(ret));
    } else {
        ESP_LOGI(TAG, "Partition size: total: %d, used: %d", total, used);
    }
    return ESP_OK;
}

esp_err_t wireless_control_webserver_start(const char *mdns_name)
{
    mdns_txt_item_t serviceTxtData[] = {
        {"board", "Snowflake Light"},
        {"path", "/"}
    };

    /**
     * @brief Compatible with homekit
     */
    char hostname[32];
    mdns_hostname_get(hostname);
    if (strcasecmp(mdns_name, hostname) != 0) {
        mdns_init();
        mdns_hostname_set(mdns_name);
        mdns_instance_name_set("Snowflake Light Control Web Server");
        ESP_ERROR_CHECK(mdns_service_add("Snowflake Light", "_http", "_tcp", 80, serviceTxtData,
                                        sizeof(serviceTxtData) / sizeof(serviceTxtData[0])));
    }
    netbiosns_init();

    ESP_ERROR_CHECK(app_init_fs());
    ESP_ERROR_CHECK(web_server_start("/www"));

    return ESP_OK;
}
