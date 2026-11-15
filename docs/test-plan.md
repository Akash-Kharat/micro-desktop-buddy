# Test Plan

## 1. Build Verification
- Run `idf.py set-target esp32s3 && idf.py build` to verify zero compiler/linker errors across all components.

## 2. Unit Tests (Unity)
- `test_personality`: Verifies initial state, tap -> `HAPPY`, shake -> `DIZZY`, and 45s idle -> `SLEEPY`.
- `test_events`: Verifies queue initialization, event posting, and payload preservation.

## 3. Hardware Integration Checks
- **Startup Diagnostics:** Confirm `micro_diagnostics_run()` reports I2C ACKs for `0x15` (Touch), `0x6B` (IMU), `0x51` (RTC), and plausible battery voltage.
- **Display & UI:** Confirm crisp 240x280 rendering, blinking eyes, status bar clock, and battery percentage.
- **Interactions:** Tap -> happy eyes + chime; shake -> dizzy eyes + dizzy SFX; short PWR press -> backlight dim toggle; long PWR press -> power off.
