# Troubleshooting

- **Board does not stay powered on battery:** Verify `micro_board_init()` sets `GPIO41` (`SYS_EN`) HIGH at boot.
- **Buzzer / LDO gets hot:** Never leave `GPIO42` floating or driven HIGH when idle. `micro_audio_stop()` uses `ledc_stop(..., 0)` to force idle-low.
- **ST7789 image shifted vertically:** Ensure `esp_lcd_panel_set_gap(panel, 0, 20)` is applied for the 240x280 panel.
- **No serial output on Windows:** Ensure `CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y` is enabled in `sdkconfig.defaults` and connect to the native USB port.
- **CST816T returns NO ACK on boot:** CST816T enters sleep when untouched; touching the screen or pulsing `GPIO13` wakes it.
