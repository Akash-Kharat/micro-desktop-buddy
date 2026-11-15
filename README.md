# micro — Desktop Buddy

An ESP-IDF firmware project for **micro**, an interactive desktop buddy running on the **Waveshare ESP32-S3-Touch-LCD-1.69** development board.

## Hardware Target

- **MCU:** ESP32-S3R8 (Dual-core LX7 @ 240 MHz, 8 MB Octal PSRAM, 16 MB Flash)
- **Display:** 1.69" ST7789V2 IPS LCD, 240x280, SPI
- **Touch:** CST816T Capacitive Touch, I2C
- **IMU:** QMI8658C 6-Axis Accelerometer + Gyroscope, I2C
- **RTC:** PCF85063ATL Real-Time Clock, I2C
- **Audio:** Passive Buzzer (LEDC PWM)
- **Power:** ETA6098 Charger, Battery Voltage ADC, `SYS_EN` / `SYS_OUT` Power Button

## Build & Flash

Ensure ESP-IDF (v6.1+) is activated in your shell, then run:

```powershell
idf.py set-target esp32s3
idf.py build
idf.py -p COMx flash monitor
```

## Documentation

- [Architecture](docs/architecture.md)
- [Hardware Map](docs/hardware-map.md)
- [Development Log](docs/development-log.md)
- [Troubleshooting](docs/troubleshooting.md)
- [Test Plan](docs/test-plan.md)
