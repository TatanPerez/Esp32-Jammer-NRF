/* main.c - BLE passive scanner + 4 modes (HW switch + web portal) + NRF24 stub for ESP32-S3
 *
 * Modos (referencia ESP32-BlueJammer Combo-Channel-Select):
 *   0 = Bluetooth clasico (79 CH, 2.402-2.480 GHz, 1 MHz)
 *   1 = Bluetooth Low Energy (40 CH, 2.400-2.4835 GHz, 2 MHz)
 *   2 = Wi-Fi (14 CH, 2.412-2.472 GHz, 20 MHz)
 *   3 = RC/Drones (1-125 CH, 2.400-2.525 GHz, 1 MHz)
 *
 * Seleccion de modo mediante:
 *   - Switch fisico de 2 bits en GPIO2 y GPIO3
 *   - Pagina web servida en modo SoftAP (http://192.168.4.1)
 */

#include <inttypes.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "driver/gpio.h"
#include "esp_bt.h"
#include "esp_bt_main.h"
#include "esp_err.h"
#include "esp_event.h"
#include "esp_gap_ble_api.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "nrf24.h"
#include "nvs_flash.h"

/* ---- Pines del switch fisico ---- */
#define GPIO_SW0 GPIO_NUM_2 /* Bit 0 del switch (HW) */
#define GPIO_SW1 GPIO_NUM_3 /* Bit 1 del switch (HW) */

/* ---- Modos de operacion ---- */
#define NUM_MODES 4
#define BLE_SCAN_DURATION_SEC 10

static const char *TAG_APP    = "APP";
static const char *TAG_BLE    = "BLE_SCAN";
static const char *TAG_HTTP   = "HTTP";
static const char *TAG_WIFI   = "WIFI_AP";
static const char *TAG_MODE   = "MODE";
static const char *TAG_JAMMER = "JAMMER";

static _Atomic uint8_t current_mode = 0;
static QueueHandle_t mode_queue = NULL;

static const char *mode_labels[NUM_MODES] = {
    "Modo 0: Bluetooth clasico",
    "Modo 1: BLE",
    "Modo 2: Wi-Fi",
    "Modo 3: RC/Drones",
};

static inline uint8_t get_current_mode(void)
{
    uint8_t mode = atomic_load_explicit(&current_mode, memory_order_relaxed);
    return (mode < NUM_MODES) ? mode : 0;
}

static inline void set_current_mode(uint8_t mode)
{
    if (mode < NUM_MODES) {
        atomic_store_explicit(&current_mode, mode, memory_order_relaxed);
    }
}

/* ---- Switch fisico 2 bits ---- */
static void switch_gpio_init(void)
{
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << GPIO_SW0) | (1ULL << GPIO_SW1),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&io_conf));
}

static void read_switch_task(void *arg)
{
    (void)arg;
    uint8_t last = 0xFF;

    while (1) {
        uint8_t bits = (uint8_t)((gpio_get_level(GPIO_SW0) << 0) |
                                 (gpio_get_level(GPIO_SW1) << 1));
        if (bits != last) {
            xQueueOverwrite(mode_queue, &bits);
            last = bits;
        }
        vTaskDelay(pdMS_TO_TICKS(30));
    }
}

static void mode_manager_task(void *arg)
{
    (void)arg;
    uint8_t rx = 0;

    while (1) {
        if (xQueueReceive(mode_queue, &rx, portMAX_DELAY) == pdTRUE) {
            if (rx < NUM_MODES) {
                set_current_mode(rx);
                ESP_LOGI(TAG_MODE, "Modo actualizado por switch: %u (%s)",
                         rx, mode_labels[rx]);
            }
        }
    }
}

/* ---- Escaner BLE pasivo (Bluedroid GAP) ---- */
static void ble_gap_cb(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t *param)
{
    switch (event) {
    case ESP_GAP_BLE_SCAN_PARAM_SET_COMPLETE_EVT:
        if (param->scan_param_cmpl.status == ESP_BT_STATUS_SUCCESS) {
            esp_ble_gap_start_scanning(BLE_SCAN_DURATION_SEC);
        } else {
            ESP_LOGE(TAG_BLE, "Error configurando parametros BLE: %d",
                     param->scan_param_cmpl.status);
        }
        break;

    case ESP_GAP_BLE_SCAN_START_COMPLETE_EVT:
        if (param->scan_start_cmpl.status != ESP_BT_STATUS_SUCCESS) {
            ESP_LOGE(TAG_BLE, "Error iniciando escaneo BLE: %d",
                     param->scan_start_cmpl.status);
        }
        break;

    case ESP_GAP_BLE_SCAN_RESULT_EVT: {
        struct ble_scan_result_evt_param *sr = &param->scan_rst;
        if (sr->search_evt == ESP_GAP_SEARCH_INQ_RES_EVT) {
            uint8_t name_len = 0;
            uint16_t total_len = (uint16_t)sr->adv_data_len + (uint16_t)sr->scan_rsp_len;
            uint8_t *adv_name = esp_ble_resolve_adv_data_by_type(
                sr->ble_adv, total_len, ESP_BLE_AD_TYPE_NAME_CMPL, &name_len);
            if (!adv_name || name_len == 0) {
                adv_name = esp_ble_resolve_adv_data_by_type(
                    sr->ble_adv, total_len, ESP_BLE_AD_TYPE_NAME_SHORT, &name_len);
            }

            char name[32] = "Sin nombre";
            if (adv_name && name_len > 0) {
                size_t copy_len = (name_len < sizeof(name) - 1) ? name_len : (sizeof(name) - 1);
                memcpy(name, adv_name, copy_len);
                name[copy_len] = '\0';
            }

            uint8_t active_mode = get_current_mode();
            ESP_LOGI(TAG_BLE,
                     "[%s] %02X:%02X:%02X:%02X:%02X:%02X RSSI=%d Nombre=\"%s\"",
                     mode_labels[active_mode],
                     sr->bda[0], sr->bda[1], sr->bda[2],
                     sr->bda[3], sr->bda[4], sr->bda[5],
                     sr->rssi, name);
        } else if (sr->search_evt == ESP_GAP_SEARCH_INQ_CMPL_EVT) {
            esp_ble_gap_start_scanning(BLE_SCAN_DURATION_SEC);
        }
        break;
    }

    default:
        break;
    }
}

static void ble_scan_init(void)
{
    ESP_LOGI(TAG_BLE, "Iniciando escaner BLE pasivo...");

    ESP_ERROR_CHECK(esp_bt_controller_mem_release(ESP_BT_MODE_CLASSIC_BT));

    esp_bt_controller_config_t bt_cfg = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_bt_controller_init(&bt_cfg));
    ESP_ERROR_CHECK(esp_bt_controller_enable(ESP_BT_MODE_BLE));
    ESP_ERROR_CHECK(esp_bluedroid_init());
    ESP_ERROR_CHECK(esp_bluedroid_enable());
    ESP_ERROR_CHECK(esp_ble_gap_register_callback(ble_gap_cb));

    esp_ble_scan_params_t scan_params = {
        .scan_type = BLE_SCAN_TYPE_PASSIVE,
        .own_addr_type = BLE_ADDR_TYPE_PUBLIC,
        .scan_filter_policy = BLE_SCAN_FILTER_ALLOW_ALL,
        .scan_interval = 0x50,
        .scan_window = 0x30,
        .scan_duplicate = BLE_SCAN_DUPLICATE_ENABLE,
    };
    ESP_ERROR_CHECK(esp_ble_gap_set_scan_params(&scan_params));
}

/* ---- Portal web HTTP ---- */
static esp_err_t http_root_handler(httpd_req_t *req)
{
    char page[2048];
    size_t offset = 0;
    uint8_t active_mode = get_current_mode();

    int n = snprintf(
        page + offset, sizeof(page) - offset,
        "<!DOCTYPE html>"
        "<html><head><meta charset=\"UTF-8\">"
        "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
        "<title>ESP32 Mode Selector</title>"
        "<style>body{font-family:Arial,sans-serif;text-align:center;margin-top:40px;}"
        "button{font-size:1.1em;padding:12px 20px;margin:6px;cursor:pointer;}</style>"
        "</head><body>"
        "<h2>Selecciona modo de operacion</h2>"
        "<form action=\"/mode\" method=\"get\">");
    if (n < 0 || (size_t)n >= sizeof(page) - offset) {
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }
    offset += (size_t)n;

    for (uint8_t i = 0; i < NUM_MODES; i++) {
        const char *sel = (active_mode == i)
                              ? "style=\"background:#4CAF50;color:white;border:none\""
                              : "";
        n = snprintf(page + offset, sizeof(page) - offset,
                     "<button name=\"mode\" value=\"%u\" %s>%s</button>",
                     i, sel, mode_labels[i]);
        if (n < 0 || (size_t)n >= sizeof(page) - offset) {
            httpd_resp_send_500(req);
            return ESP_FAIL;
        }
        offset += (size_t)n;
    }

    n = snprintf(page + offset, sizeof(page) - offset,
                 "</form><p>Modo actual: <strong>%s</strong></p>"
                 "</body></html>",
                 mode_labels[active_mode]);
    if (n < 0 || (size_t)n >= sizeof(page) - offset) {
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }

    httpd_resp_set_type(req, "text/html");
    httpd_resp_send(req, page, HTTPD_RESP_USE_STRLEN);
    return ESP_OK;
}

static esp_err_t http_mode_handler(httpd_req_t *req)
{
    size_t qlen = httpd_req_get_url_query_len(req);
    if (qlen > 0 && qlen < 64) {
        char query[64];
        char val[8];
        if (httpd_req_get_url_query_str(req, query, sizeof(query)) == ESP_OK &&
            httpd_query_key_value(query, "mode", val, sizeof(val)) == ESP_OK) {
            char *endptr = NULL;
            long parsed = strtol(val, &endptr, 10);
            if (endptr != val && *endptr == '\0' && parsed >= 0 && parsed < NUM_MODES) {
                set_current_mode((uint8_t)parsed);
                ESP_LOGI(TAG_HTTP, "Modo cambiado por web a %ld (%s)",
                         parsed, mode_labels[parsed]);
            }
        }
    }

    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", "/");
    httpd_resp_sendstr(req, "");
    return ESP_OK;
}

static void http_server_start(void)
{
    httpd_handle_t server = NULL;
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = 80;
    config.stack_size = 6 * 1024;

    ESP_ERROR_CHECK(httpd_start(&server, &config));
    ESP_LOGI(TAG_HTTP, "Servidor HTTP iniciado en puerto 80");

    httpd_uri_t root = {
        .uri = "/",
        .method = HTTP_GET,
        .handler = http_root_handler,
        .user_ctx = NULL,
    };
    httpd_uri_t mode = {
        .uri = "/mode",
        .method = HTTP_GET,
        .handler = http_mode_handler,
        .user_ctx = NULL,
    };
    ESP_ERROR_CHECK(httpd_register_uri_handler(server, &root));
    ESP_ERROR_CHECK(httpd_register_uri_handler(server, &mode));
}

/* ---- Wi-Fi SoftAP ---- */
static void wifi_ap_init(void)
{
    ESP_LOGI(TAG_WIFI, "Iniciando AP \"ESP32_ModeSel\"...");

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_ap();

    wifi_init_config_t init_cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init_cfg));

    wifi_config_t wifi_cfg = {
        .ap = {
            .ssid = "ESP32_ModeSel",
            .ssid_len = strlen("ESP32_ModeSel"),
            .password = "12345678",
            .channel = 6,
            .max_connection = 4,
            .authmode = WIFI_AUTH_WPA2_PSK,
            .pmf_cfg = {
                .required = false,
            },
        },
    };

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &wifi_cfg));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI(TAG_WIFI, "AP listo, IP: 192.168.4.1");
}

/* =====================================================================
 * TAREA DE JAMMER BLUETOOTH (STUB - CON ESPACIO PARA IMPLEMENTACION)
 * =====================================================================
 *
 * Esta tarea maneja la logica de transmision con los dos modulos NRF24.
 * El usuario debe rellenar el codigo dentro del bloque marcado.
 */
static void jammer_bluetooth_task(void *arg)
{
    (void)arg;
    ESP_LOGI(TAG_JAMMER, "Iniciando tarea jammer Bluetooth (stub)...");

    esp_err_t ret = nrf24_driver_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG_JAMMER, "Error al inicializar driver NRF24: %s", esp_err_to_name(ret));
        vTaskDelete(NULL);
        return;
    }
    ESP_LOGI(TAG_JAMMER, "Driver NRF24 inicializado");

    while (1) {
        uint8_t active_mode = get_current_mode();
        ESP_LOGI(TAG_JAMMER, "Modo actual: %u (%s)",
                 active_mode, mode_labels[active_mode]);

        /* =====================================================================
         * AQUI IRAN LAS FUNCIONES DE TRANSMISION DE JAMMER BLUETOOTH
         * =====================================================================
         *
         * Segun el modo activo (active_mode), aqui se debe implementar:
         *   1. Lectura del registro RF_CH del NRF24.
         *   2. Configuracion de TX_ADDR y payload.
         *   3. Escritura del payload en el FIFO de TX.
         *   4. Pulso en CE1 / CE2 para iniciar la transmision.
         *   5. Lectura del registro STATUS para confirmar TX completo.
         *   6. Hopping de canal RF_CH acorde al modo seleccionado.
         *
         * Este codigo NO se implementa por restricciones de politica de seguridad.
         * ===================================================================== */

        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

/* ---- Punto de entrada ---- */
void app_main(void)
{
    ESP_LOGI(TAG_APP, "=== ESP32-S3 BLE Scanner + 4 Modos + NRF24 Stub ===");

    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    switch_gpio_init();

    mode_queue = xQueueCreate(1, sizeof(uint8_t));
    if (!mode_queue) {
        ESP_LOGE(TAG_APP, "No se pudo crear la cola de modo");
        return;
    }

    wifi_ap_init();
    http_server_start();
    ble_scan_init();

    xTaskCreate(mode_manager_task, "mode_mgr", 4 * 1024, NULL, 4, NULL);
    xTaskCreate(read_switch_task, "sw_reader", 4 * 1024, NULL, 4, NULL);
    xTaskCreate(jammer_bluetooth_task, "jammer_bt", 8 * 1024, NULL, 5, NULL);
}
