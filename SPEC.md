# RaccoWave — SPEC Técnica de Arquitectura

## 1. Objetivo y restricciones de hardware
- **Placa objetivo:** ESP32 clásico (`esp32dev`), **4 MB flash**, **sin PSRAM**.
- **Modo:** Periférico RF/IR **headless** conectado por USB-OTG a un teléfono Android.
- **Sin pantalla, sin botones físicos, sin WebUI pesada.**
- **Hardware físico conectado:**
  1. Wi-Fi (2.4 GHz) y BLE integrados del ESP32.
  2. 1× CC1101 (Sub-GHz, bus SPI compartido).
  3. 1× NRF24L01 (2.4 GHz, bus SPI compartido, CS/CE independientes).
  4. IR TX (LED con transistor) e IR RX (receptor demodulado).
- **Alcance:** Análisis, diagnóstico, captura/reproducción de pruebas en laboratorio y detectores pasivos (*Jam Detector*, *Rogue AP*, *Deauth Detector*, *Hidden AP*, *Tracker Detector*). Quedan explícitamente fuera el jamming activo, los exploits y el BLE spam.

## 2. Mapa de pines (GPIO) — ESP32 Clásico (sin pines de *strapping*)

| Función | GPIO | Dirección | Notas |
|---|---|---|---|
| `SPI_SCK` (compartido) | `18` | Output | VSPI CLK estándar |
| `SPI_MISO` (compartido) | `19` | Input | VSPI MISO estándar |
| `SPI_MOSI` (compartido) | `23` | Output | VSPI MOSI estándar |
| `CC1101_CSN` | `27` | Output | Activo LOW (pull-up 10 kΩ recomendado) |
| `CC1101_GDO0` | `26` | I/O | Compatible con RMT/ISR para OOK/ASK |
| `CC1101_GDO2` *(opc.)* | `35` | Input-only | Sin pull-up interno |
| `NRF24_CSN` | `25` | Output | Activo LOW (pull-up 10 kΩ recomendado) |
| `NRF24_CE` | `16` | Output | Forzar LOW al inicio y al usar CC1101 |
| `IR_TX` | `17` | Output | Excitación de transistor (en ESP32 con PSRAM usar `13`) |
| `IR_RX` | `32` | Input | Receptor demodulado (admite pull-up interno) |

**Pines libres de reserva:** `13, 14, 21, 22, 33, 34, 36, 39` (I2C `21/22` disponibles).

## 3. Esquema de particiones (`firmware/partitions.csv` — 4 MB)
```csv
# Name,   Type, SubType, Offset,   Size,     Flags
nvs,      data, nvs,     0x9000,   0x6000,
phy_init, data, phy,     0xf000,   0x1000,
factory,  app,  factory, 0x10000,  0x3B0000,
littlefs, data, spiffs,  0x3C0000, 0x40000,
```
- `factory`: **3.69 MB**
- `littlefs`: **256 KB**
- `nvs`: **24 KB**

## 4. Protocolo USB-Serial (`[0xAD 0xDE]`, compatible con `NRSuite-Android`)
```text
[0xAD][0xDE][type:1B][id:1B][len:4B LE][payload:N bytes]
```
- `type`: `0x01` CMD, `0x02` RESP, `0x03` EVENT, `0x04` BIN_STREAM (espectro crudo / futuro PCAP), `0x05` ACK.
- **Baudrate inicial:** `115200` (8N1).
- **Cero logs de texto sueltos** en `Serial` (`CORE_DEBUG_LEVEL=0`).
- **BIN_STREAM subtipos:**
  - `0x10` CC1101 sweep: `[sub:1B][seq:2B LE][start_khz:4B LE][step_khz:4B LE][bins:1B][rssi_i8[bins]]`
  - `0x20` NRF24 sweep: `[sub:1B][seq:2B LE][ch_start:1B][ch_count:1B][levels_u8[ch_count]]`

## 5. Arquitectura modular *drop-in* (`IModule`)
Cada módulo vive en `firmware/src/modules/<nombre>/`, se activa mediante flag `-DMOD_<NOMBRE>=1` en `platformio.ini`, y se registra en `ModuleManager`. El comando `STATUS` reporta automáticamente `"caps": [...]` para que la app Android habilite solo las pantallas disponibles.

## 6. Fases de implementación
- **Fase 0:** Base headless compilable (`FrameCodec`, `spi_bus`, `IModule`, `ModuleManager`, `PING`/`STATUS`/`STOP_ALL`, `tools/serial_test.py`).
- **Fase 1:** Módulo `ir` (`IRremoteESP8266`, RX/TX `parsed` + `raw`).
- **Fase 2:** Módulo `cc1101` (calibración Bruce, barrido RSSI `BIN_STREAM`, preset OOK, *Jam Detector*).
- **Fase 3:** Módulo `nrf24` (`RF24` seguro, barrido RPD `BIN_STREAM`, monitor por `bucket_ms`, sniffer pasivo, *Jam Detector*).
- **Fase 4:** Módulos `wifi` (scan 2.4 GHz, base monitor/PCAP/detectores) y `ble` (`NimBLE`, scan + manufacturer parser).
- **Fase 5:** App Android híbrida (USB-OTG + hardware nativo del celular: IR blaster, Wi-Fi 5/6 GHz, BT, GPS, brújula).
