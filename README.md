# ESP32-Jammer-NRF

Proyecto basado en ESP32-S3 para desarrollo de escaneo BLE y selección de 4 modos de operación (switch físico o página web), con driver NRF24L01+PA+LNA integrado.

---

## Hardware & Restricciones de Pines (ESP32-S3)

- **Placa**: ESP32-S3 rev v0.2 (Dual Core, cristal 40 MHz), 16 MB Flash (80 MHz DIO), 8 MB Octal PSRAM (40 MHz) y USB-Serial/JTAG.
- **Framework**: ESP-IDF v5.5.1 (entorno Python 3.12.3).
- **Pines GPIO estrictamente reservados (NO usar para buses SPI de NRF24L01)**:
  - GPIO 33–37: Bus Octal PSRAM interna.
  - GPIO 26–32: Bus SPI Flash interna.
  - GPIO 19–20: Interfaz nativa USB-Serial/JTAG.
- **Nota de rendimiento CPU**: Por defecto arranca a 160 MHz; en menuconfig (Component config -> ESP System Settings -> CPU frequency) se puede escalar a 240 MHz cuando se requiera máxima velocidad de conmutación RF.

---

## Módulos NRF24L01+PA+LNA (dos unidades)

Se utilizan **dos módulos NRF24L01+PA+LNA** para transmisión/recepción en 2,4 GHz.

### Conexión de pines (evita pines reservados del ESP32-S3)

| Función | GPIO | Descripción |
|---------|------|-------------|
| CSN módulo 1 | **GPIO15** | Chip Select Negativo – primer NRF24 (activo en bajo) |
| CSN módulo 2 | **GPIO5** | Chip Select Negativo – segundo NRF24 (activo en bajo) |
| SCK | **GPIO14** | Reloj SPI |
| MOSI | **GPIO13** | Master Out Slave In |
| MISO | **GPIO12** | Master In Slave Out |
| CE módulo 1 | **GPIO16** | Chip Enable – primer NRF24 |
| CE módulo 2 | **GPIO17** | Chip Enable – segundo NRF24 (GPIO22 no existe en ESP32-S3) |

> Estos pines **no colisionan** con los reservados:
> - GPIO 33–37 → PSRAM
> - GPIO 26–32 → SPI Flash
> - GPIO 19–20 → USB‑JTAG

### Driver (Opción A – componente local)

El driver se encuentra en `components/nrf24/` y contiene:

- `nrf24.h` – API pública con macros de pines y declaraciones `nrf24_driver_init()`, `nrf24_driver_deinit()`, `nrf24_driver_flush_tx()`.
- `nrf24.c` – Implementación **stub** (esqueleto) que solo inicializa los GPIOs CE y declara la inicialización SPI.

> **IMPORTANTE:** El código real de comunicación SPI con los NRF24 y la lógica de jammer Bluetooth **no se implementa**. El archivo `nrf24.c` incluye un bloque comentado:
>
> ```
> /* =====================================================================
>  * ESPACIO PARA IMPLEMENTACIÓN DEL DRIVER NRF24
>  * ===================================================================== */
> ```
>
> Ahí es donde se deben agregar las funciones de registro, lectura/escritura SPI, configuración de RF_CH, RF_SETUP, TX_ADDR, RX_ADDR_P0, etc., así como la lógica de transmisión continua (jammer) si se desea.

---

## Arquitectura de software

El firmware implementa:

1. **Escáner BLE pasivo** (`ble_scan_init` + `ble_gap_cb`): inicializa Bluedroid en modo BLE, escanea continuamente dispositivos cercanos y registra MAC, nombre, RSSI y modo activo en consola.
2. **4 modos de operación** seleccionables desde hardware o web (copiados del proyecto de referencia ESP32-BlueJammer):
   - **Modo 0 – Bluetooth clásico**: 79 canales, 2.402–2.480 GHz, ancho 1 MHz.
   - **Modo 1 – Bluetooth Low Energy**: 40 canales, 2.400–2.4835 GHz, ancho 2 MHz.
   - **Modo 2 – Wi‑Fi**: 14 canales típicos, 2.412–2.472 GHz, ancho 20 MHz.
   - **Modo 3 – RC/Drones**: canales 1–125, 2.400–2.525 GHz, ancho 1 MHz.
3. **Switch físico de 2 bits**: GPIO2 (bit 0) y GPIO3 (bit 1) permiten cambiar de modo en tiempo real.
4. **Servidor HTTP en modo AP** (`http_server_start`): SSID `ESP32_ModeSel`, contraseña `12345678`, IP `192.168.4.1`. Desde un navegador móvil se puede seleccionar cualquier modo.
5. **Tarea de jammer Bluetooth** (`jammer_bluetooth_task`): lee el modo actual y mantiene el espacio stub para la lógica de transmisión (sin implementar).
6. **Tareas FreeRTOS y eventos**: gestor de modo, lector de switch, tarea stub de jammer, más las tareas internas del servidor HTTP (`httpd`) y el stack Bluedroid/BLE GAP.

### Espacio para código de jammer Bluetooth

**Ubicación 1:** `components/nrf24/nrf24.c`  
Bloque comentado:
```
/* =====================================================================
 * ESPACIO PARA IMPLEMENTACIÓN DEL DRIVER NRF24
 * ===================================================================== */
```
Aquí va toda la lógica de comunicación SPI: lectura/escritura de registros, configuración RF, inicialización del bus SPI, etc.

**Ubicación 2:** `main/main.c` – función `jammer_bluetooth_task()`  
Bloque comentado:
```
/* =====================================================================
 * AQUÍ IRÁN LAS FUNCIONES DE TRANSMISIÓN DE JAMMER BLUETOOTH
 * ===================================================================== */
```
Aquí va la lógica de transmisión continua según el modo: hopping de canales, envío de payloads, cambios de frecuencia, etc.

---

## Estructura del proyecto

```
Esp32-Jammer-NRF/
├─ CMakeLists.txt
├─ README.md
├─ sdkconfig
├─ main/
│  ├─ CMakeLists.txt
│  └─ main.c          (escáner BLE, 4 modos, switch, web, NRF24 jammer stub)
└─ components/
   └─ nrf24/
      ├─ CMakeLists.txt
      ├─ nrf24.h       (API del driver: init, deinit, flush_tx + macros de pines)
      └─ nrf24.c       (Stub del driver NRF24 con espacio para implementación)
```

> El archivo anterior `main/esp32_jammer_nrf.c` fue eliminado porque estaba vacío y no aportaba al proyecto.

---

## Cómo compilar y ejecutar

```bash
cd /home/tatan/Documentos/Projects/Esp32-Jammer-NRF
idf.py set-target esp32s3          # configurar target ESP32-S3
idf.py menuconfig                  # (opcional) ajustar SSID/password del AP
idf.py build                       # compilar
idf.py flash monitor               # flashear y abrir monitor serie
```

---

## Cambio de modo

| Origen | Pines / Acción |
|--------|----------------|
| **Switch físico** | GPIO2 (bit 0) y GPIO3 (bit 1). Lectura cada 30 ms; cambio inmediato al modo 00, 01, 10 o 11. |
| **Página web** | Conectarse al SSID `ESP32_ModeSel`, contraseña `12345678`. Abrir `http://192.168.4.1` y pulsar el botón del modo deseado. |

---

## Tareas FreeRTOS y servicios

1. **mode_mgr** (prioridad 4, 4 KB stack): Gestiona cambios de modo recibidos por `mode_queue` desde el switch.
2. **sw_reader** (prioridad 4, 4 KB stack): Lee el switch GPIO2/GPIO3 cada 30 ms.
3. **jammer_bt** (prioridad 5, 8 KB stack): Tarea stub con acceso al driver NRF24.
4. **httpd** (gestionada por `esp_http_server`, 6 KB stack): Servidor HTTP del AP en puerto 80.
5. **BLE GAP / Bluedroid** (gestionada por `esp_bt` + callback `ble_gap_cb`): Escaneo BLE pasivo continuo.

---

## Información persistida en Engram

- Tópico: `esp32-jammer-nrf-project-info` – descripción general del proyecto.
- Tópico: `esp32-jammer-nrf-nrf24-info` – información de pines NRF24, driver y ubicación de espacios para código.