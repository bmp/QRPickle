# Installing, updating and building

Back to the [README](../README.md); features and screens: [FEATURES.md](FEATURES.md).

## Easy Web Installation (No Software Required)

**One-click installer (from v0.2.0):** open **[quixotic.bharathpalavalli.com/QRPickle/install](https://quixotic.bharathpalavalli.com/QRPickle/install/)** in Chrome or Edge, pick a version (the latest is preselected; the last five releases are listed), connect the CYD by USB and click **Install**. It writes everything, including the filesystem. If you're updating a device that already has profiles, back up first: [Back up before updating the files](https://quixotic.bharathpalavalli.com/QRPickle/manual/#back-up-before-updating-the-files).

**Manual alternative:** flash the release files with the Espressif Web Flasher.

1. Connect your CYD to your computer via USB.
2. Open the **[Espressif Web Flasher Tool](https://espressif.github.io/esptool-js/)**.
3. Set your baud rate to `921600` and click **Connect**.
4. Add the release files to the flash tool using their exact partition offsets:
   <!-- BEGIN generated: flash offsets (scripts/gen_flash_docs.py from partitions.csv) -->
   * **`0x1000`** ➔ `bootloader.bin`
   * **`0x8000`** ➔ `partitions.bin`
   * **`0xE000`** ➔ `boot_app0.bin`
   * **`0x10000`** ➔ `firmware.bin`
   * **`0x3D0000`** ➔ `littlefs.bin`
   <!-- END generated: flash offsets -->
5. Click **Program** and wait for the process to finish. The device will automatically reboot into QRPickle!
6. And the device should boot up, and create a WiFi access-point called `QRPickle-Setup` protected with the admin password shown on the device's **Network** screen (see [Web Console Login](#web-console-login)).

## Downloading Pre-Compiled Releases

You do not need to install VS Code or PlatformIO to use QRPickle. Pre-compiled binaries for the CYD are available in the repository releases.

**[Download the latest release binaries](https://github.com/bmp/QRPickle/releases/latest)** (every release also lists `firmware.bin.sha256` for integrity checks)

The release folder contains the following files:
* `firmware.bin` (The core C++ application, the default edition), or `firmware-<edition>.bin` for another edition
  ([editions](FEATURES.md)): write the one you want in place of `firmware.bin` below
* `littlefs.bin` (the web console and other files)
* `bootloader.bin` & `partitions.bin` (Low-level ESP32 boot structures)
* `License`, `THIRD_PARTY_NOTICES.md` and the font licences (`OFL-*.txt`) (in the ZIP)
* `boot_app0.bin` (marks the first app slot as the one to start)

**Flashing from a terminal** (when a browser can't connect): install
`esptool` (`pipx install esptool`, or use PlatformIO's copy), connect the CYD and run, from the folder with
the downloaded files:

```bash
# Firmware only: settings, profiles and the web console files stay (only when the CYD already runs v0.4 or later)
esptool --chip esp32 --port /dev/ttyUSB0 write_flash 0xe000 boot_app0.bin 0x10000 firmware.bin
# Everything (a new board, or moving from v0.3 to v0.4: settings stay); add "erase_flash" first only for a clean start, which also clears settings
esptool --chip esp32 --port /dev/ttyUSB0 write_flash 0x1000 bootloader.bin 0x8000 partitions.bin \
  0xe000 boot_app0.bin 0x10000 firmware.bin 0x3D0000 littlefs.bin
```

The port is `/dev/ttyUSB0` on Linux, `/dev/cu.usbserial-…` on macOS, `COM3` (or similar) on Windows. Older
`esptool` versions are called `esptool.py`.

**Web installer on Linux.** Chromium 154 on Linux (seen with the Flatpak and Fedora builds) doesn't set the serial
port's speed: the port keeps its previous speed, 9600 after plugging in, and the installer reports "Failed to
initialize". Run `stty -F /dev/ttyUSB0 115200` before installing, or set it automatically whenever a CH340 board
is plugged in with a udev rule (`/etc/udev/rules.d/99-ch340.rules`, then `sudo udevadm control --reload-rules`
and replug):

```
SUBSYSTEM=="tty", ATTRS{idVendor}=="1a86", ATTRS{idProduct}=="7523", MODE="0660", TAG+="uaccess", RUN+="/usr/bin/stty -F /dev/%k 115200"
```

Then hold **BOOT** while clicking Install and release it once installing starts (the browser can't switch the CYD
into download mode by itself there). Other Chromium-based browsers on Linux may behave the same.

## Partition System & Memory Map

This project utilizes a heavily customized partition table (`partitions.csv`) to fit a complex FreeRTOS application, LVGL graphics, a web console, and an Over-The-Air (OTA) update system into a standard 4MB ESP32 flash chip.

The full flash map, from the start of the chip. The bootloader and the partition table sit at fixed addresses before the first partition; the rest comes from `partitions.csv`:

<!-- BEGIN generated: partitions (scripts/gen_flash_docs.py from partitions.csv) -->
| Address | Region | Size | Contents | Written at install |
| :--- | :--- | :--- | :--- | :--- |
| `0x001000` | Bootloader |  | ESP32 second-stage bootloader | `bootloader.bin` |
| `0x008000` | Partition table |  | The table below | `partitions.bin` |
| `0x009000` | **`nvs`** | `0x005000` (20 KB) | Settings: WiFi, callsign, keys, admin password | Kept (cleared only by "Erase device") |
| `0x00E000` | **`otadata`** | `0x002000` (8 KB) | Which app slot boots (`app0` or `app1`) | `boot_app0.bin` (boot `app0`) |
| `0x010000` | **`app0`** | `0x1E0000` (1.875 MB) | Firmware slot 1 | `firmware.bin` |
| `0x1F0000` | **`app1`** | `0x1E0000` (1.875 MB) | Firmware slot 2: updates (web upload or Cloud OTA) are written to whichever slot isn't running, so a failed update can roll back | Not written |
| `0x3D0000` | **`spiffs`** | `0x030000` (192 KB) | LittleFS: web console (`www/`), images, saved profiles | `littlefs.bin` |
<!-- END generated: partitions -->

This is the layout since v0.4 (larger firmware slots, a smaller file system). Releases before v0.4 used another layout: a CYD moves to this one with one full install over USB, which keeps the settings but erases the files (profiles, logos): download a backup first. Don't update an older version with the firmware alone (web console, Cloud OTA or the firmware-only command below). Changing `partitions.csv` again would need the same move for every CYD in use.

## Production Pipeline & Flashing

The project is built entirely within **PlatformIO** (VS Code).

### 1. Pre-Flight Setup
Supported boards (no soldering needed). What else you need (USB cable, the optional BME280 sensor) and the wiring are in **[Hardware and Wiring](HARDWARE.md)**.

The supported boards and their status: [board list](BOARDS.md).

### 2. Uploading the Filesystem (Web Console & Profiles)
Before the firmware will function fully (especially the web console), you must write the `data/` folder to the LittleFS partition.
```bash
pio run --target uploadfs
```
**Warning:** writing the filesystem replaces the whole LittleFS partition, which **erases saved profiles and splash logos** when done by USB (`uploadfs`, esptool or the web installer); back up first, passwords and keys included: [Back up before updating the files](https://quixotic.bharathpalavalli.com/QRPickle/manual/#back-up-before-updating-the-files). The web console's filesystem upload keeps profiles, their passwords and keys (since v0.3.7), and logos. Settings stored in NVS (WiFi, callsign, keys, admin password) are kept, unless you tick "Erase device" in the web installer.

### 3. Compiling and Flashing the Core Firmware
Compile the C++ source and burn the binary to the ESP32 via USB.
```bash
pio run --target upload
```

### 4. Over-The-Air (OTA) Updates
Once deployed in the field, further updates can be pushed wirelessly. Compile your firmware in PlatformIO to generate `firmware.bin` or `littlefs.bin`, open the web console's **Updates** page (From a file), and push the payload directly over your local network.

Designed for operational reliability out in the field. Keep the signal clean, the power consumption managed, and the heap layout stable. 73!
