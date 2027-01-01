# Over-the-air updates

The device reads `version.json` from the latest GitHub release 20 s after Wi-Fi connects, then every
12 hours (`CONFIG_MICRO_OTA_CHECK_HOURS`). If the version is newer than its own, it downloads the app,
saves the pet's memory and restarts.

## Publish an update

1. Raise the version in `version.txt` (`MAJOR.MINOR.PATCH`) and run `idf.py build`.
2. Create a GitHub release, not marked as a pre-release, with two files attached:
   - `build/micro.bin`
   - `version.json`:
     ```json
     {"version": "0.3.0", "url": "https://github.com/Akash-Kharat/micro-desktop-buddy/releases/download/v0.3.0/micro.bin", "min_assets": 1}
     ```

Try every release on one device before publishing: all devices install it within about 12 hours.

## Flash layout

| Partition | Size | Content |
|---|---|---|
| `nvs` | 24 KB | Pet memory and Wi-Fi settings. Do not move it. |
| `ota_0`, `ota_1` | 2.5 MB each | The running app and the previous / next one |
| `assets` | 10.9 MB | Cat frames (`components/micro_ui/neko3d_frames.bin`) |

Updates replace the app only. New cat frames need a USB flash: raise the asset version given to
`png2lvgl.py` and `NEKO3D_ASSET_VERSION` in `micro_ui.c`, and set `min_assets` in `version.json` so
devices with older frames skip the update. `idf.py app-flash` skips rewriting the frames.

A device on the old single-app layout needs one full USB flash (`idf.py flash`) to get this one.

## What happens when an update goes wrong

- Wrong, damaged or incomplete file: refused, and the device stays on its current version.
- New version crashes or restarts in its first 30 s: the bootloader returns to the previous version.
- The same version fails 3 times: it is skipped until a newer one is published.

Updates are not signed yet. Anyone who can publish to the GitHub repository can update every device.
