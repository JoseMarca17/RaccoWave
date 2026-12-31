# RaccoWave

Estación portátil de análisis RF/IR y diagnóstico compuesta por:
- **`firmware/`**: Firmware **headless** modular para **ESP32 clásico** (4 MB flash, sin PSRAM), conectado por USB-OTG a Android.
- **`tools/serial_test.py`**: Cliente Python CLI para validar tramas binarias `[0xAD 0xDE]` antes de conectar la app móvil.
- **`android/`** *(próxima etapa)*: App Kotlin híbrida que combina los módulos del ESP32 con el hardware nativo del teléfono (IR blaster, Wi-Fi 5/6 GHz, Bluetooth, GPS, brújula, almacenamiento).

## Estructura

```text
RaccoWave/
├── SPEC.md                 # Arquitectura, mapa GPIO, particiones, protocolo y fases
├── tools/
│   └── serial_test.py      # Cliente de prueba USB-Serial [0xAD 0xDE]
└── firmware/
    ├── platformio.ini      # Flags -DMOD_*=1 para activar/desactivar plugins
    ├── partitions.csv      # nvs 24K + phy 4K + factory 3.69M + littlefs 256K
    └── src/
        ├── main.cpp
        ├── core/           # config_pins, spi_bus, IModule, ModuleManager, FrameCodec
        └── modules/
            ├── ir/         # IRremoteESP8266 (TX/RX parsed + raw)
            ├── cc1101/     # SmartRC-CC1101 (espectro, calibración, OOK, jam detect)
            ├── nrf24/      # RF24 (espectro RPD, monitor, sniffer pasivo, jam detect)
            ├── wifi/       # Wi-Fi 2.4 GHz (scan, monitor/PCAP, detectores pasivos)
            └── ble/        # NimBLE (scan, manufacturer parser, GATT, beacon, tracker)
```

## Compilación (PlatformIO)

```bash
cd firmware
pio run
```

## Prueba rápida por USB-Serial

```bash
python3 tools/serial_test.py --port /dev/ttyUSB0 ping
python3 tools/serial_test.py --port /dev/ttyUSB0 status
```

## Atribuciones

- Lógica de radio/IR de bajo nivel adaptada selectivamente de [Bruce](https://github.com/pr3y/Bruce) (sin UI/TFT, sin módulos ajenos, sin jamming/exploits/spam).
- Protocolo binario USB-Serial `[0xAD 0xDE]` compatible con `NRSuite-Android`.
