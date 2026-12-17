/* nrf24.c - Driver NRF24L01+PA+LNA para ESP32-S3 (componente local)
 *
 * Este archivo es el esqueleto del driver. La logica de comunicacion SPI
 * se implementa en el espacio reservado abajo.
 *
 * NOTA: El codigo de transmision RF / jammer NO se implementa aqui.
 */

#include "nrf24.h"
#include "esp_log.h"
#include "driver/spi_master.h"

static const char *TAG = "NRF24";

/* =====================================================================
 * ESPACIO PARA IMPLEMENTACIÓN DEL DRIVER NRF24
 * ---------------------------------------------------------------------
 * Aqui iran el handle SPI (spi_device_handle_t) y las funciones de
 * lectura/escritura de registros, configuracion de frecuencia, potencia,
 * etc.
 *
 * Para el modulo NRF24L01+PA+LNA, los registros tipicos son:
 *   CONFIG, EN_AA, EN_RXADDR, SETUP_AW, SETUP_RETR, RF_CH, RF_SETUP,
 *   STATUS, RX_ADDR_P0..P5, TX_ADDR, RX_PW_P0..P5, FIFO_STATUS, etc.
 * ===================================================================== */

/* --------------------------------------------------------------------- */
esp_err_t nrf24_driver_init(void)
{
    ESP_LOGI(TAG, "Inicializando driver NRF24 (stub)...");

    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << NRF24_CE1) | (1ULL << NRF24_CE2) |
                        (1ULL << NRF24_CS1) | (1ULL << NRF24_CS2),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };

    esp_err_t ret = gpio_config(&io_conf);
    if (ret != ESP_OK) {
        return ret;
    }

    /* CE en bajo (radio inactiva) y CSN en alto (SPI deseleccionado) */
    gpio_set_level(NRF24_CE1, 0);
    gpio_set_level(NRF24_CE2, 0);
    gpio_set_level(NRF24_CS1, 1);
    gpio_set_level(NRF24_CS2, 1);

    /* Configurar bus SPI cuando se implemente la comunicacion real:
     *   spi_bus_config_t bus_cfg = { ... };
     *   spi_device_interface_config_t dev1_cfg = { .spics_io_num = NRF24_CS1, ... };
     *   spi_device_interface_config_t dev2_cfg = { .spics_io_num = NRF24_CS2, ... };
     */

    ESP_LOGI(TAG, "Driver NRF24 inicializado (modo stub - sin comunicacion SPI activa)");
    return ESP_OK;
}

/* --------------------------------------------------------------------- */
void nrf24_driver_deinit(void)
{
    ESP_LOGI(TAG, "Desactivando driver NRF24...");
    gpio_set_level(NRF24_CE1, 0);
    gpio_set_level(NRF24_CE2, 0);
    gpio_set_level(NRF24_CS1, 1);
    gpio_set_level(NRF24_CS2, 1);
}

/* --------------------------------------------------------------------- */
bool nrf24_driver_flush_tx(void)
{
    /* En modo stub siempre devuelve true */
    return true;
}

/* =====================================================================
 * FIN DEL ESPACIO DE DRIVER NRF24
 * ===================================================================== */
