# Hardware Map (Waveshare ESP32-S3-Touch-LCD-1.69)

| Peripheral | Chip / Type | Bus / Interface | Pins / Address |
| :--- | :--- | :--- | :--- |
| **LCD Display** | ST7789V2 (240x280) | SPI2 (`40 MHz`) | DC=`GPIO4`, CS=`GPIO5`, SCK=`GPIO6`, MOSI=`GPIO7`, RST=`GPIO8`, BL=`GPIO15` |
| **Touch** | CST816T | I2C0 (`400 kHz`) | Addr `0x15`, SDA=`GPIO11`, SCL=`GPIO10`, RST=`GPIO13`, INT=`GPIO14` |
| **IMU** | QMI8658C | I2C0 (`400 kHz`) | Addr `0x6B`, SDA=`GPIO11`, SCL=`GPIO10`, INT1=`GPIO38` |
| **RTC** | PCF85063ATL | I2C0 (`400 kHz`) | Addr `0x51`, SDA=`GPIO11`, SCL=`GPIO10`, INT=`GPIO39` |
| **Buzzer** | Passive Buzzer | LEDC PWM | `GPIO42` (must remain LOW when idle) |
| **Battery ADC** | Voltage Divider (200k/100k) | ADC1_CH0 | `GPIO1` (scale `3.0x`) |
| **Power Control** | ETA6098 / Latch | GPIO | `SYS_OUT`=`GPIO40`, `SYS_EN`=`GPIO41` |
| **BOOT Button** | Key1 | GPIO | `GPIO0` |
| **USB Serial/JTAG** | Native USB | USB | D-=`GPIO19`, D+=`GPIO20` |
