#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "driver/gpio.h"
#include "esp_err.h"

// NRF24L01+PA+LNA driver stub for ESP32-S3.
// Keeps the hardware pinout and lifecycle API ready for user SPI implementation.

// Valid ESP32-S3 GPIOs (avoids reserved PSRAM 33-37, Flash 26-32, USB-JTAG 19-20).
#define NRF24_CS1  GPIO_NUM_15  // CSN module 1 (active low)
#define NRF24_CS2  GPIO_NUM_5   // CSN module 2 (active low)
#define NRF24_CE1  GPIO_NUM_16  // CE module 1
#define NRF24_CE2  GPIO_NUM_17  // CE module 2 (GPIO22 does not exist on ESP32-S3)
#define NRF24_SCK  GPIO_NUM_14  // SPI Clock
#define NRF24_MOSI GPIO_NUM_13  // SPI Master Out Slave In
#define NRF24_MISO GPIO_NUM_12  // SPI Master In Slave Out

// Initializes the NRF24 control GPIOs (and SPI bus once implemented).
esp_err_t nrf24_driver_init(void);

// Deinitializes the NRF24 driver and releases resources.
void nrf24_driver_deinit(void);

// Flushes pending TX FIFO data (stub returns true).
bool nrf24_driver_flush_tx(void);
