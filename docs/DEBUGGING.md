# Debugging QRPickle

## Log levels

Two kinds of serial output exist:

- **App logs**, such as `[Wi-Fi]`, `[SOTA]`, `[OTA Guard]`, `[CRASHLOG]` and `[Config]`. These are plain `Serial.print` calls and are **always on**, in every build.
- **Framework logs** (`[  1234][D][HTTPClient.cpp:303] ...`) come from Arduino-ESP32 and are controlled by `CORE_DEBUG_LEVEL`:

| Level | Name | Shows |
|---|---|---|
| 0 | None | nothing |
| **1** | **Error** | errors only. **Release builds (`cyd`) use this.** |
| 2 | Warn | + warnings |
| 3 | Info | + info |
| **4** | **Debug** | + HTTP requests, WiFi events, TLS details. **`cyd-debug` uses this.** |
| 5 | Verbose | everything (very noisy; can slow the device) |

### Which build to use

| Environment | Command | Level | Use |
|---|---|---|---|
| `cyd` (default) | `pio run -t upload` | 1 | Normal use and **all releases** |
| `cyd-debug` | `pio run -e cyd-debug -t upload` | 4 | Chasing network, WiFi or HTTP problems |

`cyd-debug` is larger than `cyd` (each build prints its share of the OTA slot). The size guard still applies.

> **Do not share level-4 logs publicly.** At level 4, HTTPClient prints full request URLs, which included the **OpenWeather API key** (review 3.5b). Mask the key before pasting a log anywhere, or reproduce the problem with the `cyd` build. Never release a `cyd-debug` build.

### Changing the level

The level is set **once per environment** in `platformio.ini`; the shared flags live in `[common]`:
```ini
[env:cyd]
build_flags = ${common.build_flags}
    -DCORE_DEBUG_LEVEL=1
```
Don't try to override it with `-UCORE_DEBUG_LEVEL -DCORE_DEBUG_LEVEL=4` in an `extends`-ed environment. PlatformIO keeps the **first** definition of a duplicated `-D` macro, so the override is silently ignored. That happened on 2026-10-07 and was caught with a compile-time probe.

For another level (e.g. 3 = Info), temporarily change the number in `[env:cyd-debug]`. A `PLATFORMIO_BUILD_FLAGS=-DCORE_DEBUG_LEVEL=…` override does **not** work, for the same first-definition reason.

## Reading the serial log

```bash
pio device monitor -b 115200 -f esp32_exception_decoder
```
The exception decoder turns crash backtraces into file:line. Exit with Ctrl+C. Close the monitor before flashing (the port can only be open once).

## After a crash or freeze

Every boot after an **abnormal reset** (watchdog, panic, brownout) prints the last step each task reached:
```
[CRASHLOG] previous reset reason=5, last steps:
[CRASHLOG]   loop     step=7 t=11585 ms core=1
[CRASHLOG]   aprs     step=2 t=6435 ms core=0
...
```
- **Reset reasons** (`esp_reset_reason_t`): 4 = panic, 5 = interrupt watchdog, 6 = task watchdog, 7 = other watchdog, 9 = brownout.
- **Steps:** the numbers are `crashlog::mark(slot, step)` calls in the code; search for the slot name (e.g. `SLOT_APRS`) to see what each step means. Steps 101–105 come from `connect_host()` (101 DNS start, 102 DNS failed, 103 connecting, 104 connected, 105 connect failed). The `space` slot (satellite feed download): 1 start, 2 connecting, 3 request sent, 4 writing the file, 5 done.
- **Adding a breadcrumb** is cheap: `crashlog::mark(crashlog::SLOT_LOOP, 42);` (`src/core/crashlog.h`).

This is how the boot freeze (review 3.14) was traced to a non-thread-safe DNS call even though the crash printed nothing.

### Hangs (loop watchdog)

`loop()` runs under the task watchdog with a 30s timeout (`enableLoopWDT()` in `setup()`). A hang reboots the device and prints `Task watchdog got triggered` plus a backtrace. Decode it with:
```bash
~/.platformio/packages/toolchain-xtensa-esp-elf/bin/xtensa-esp32-elf-addr2line -pfiaC -e .pio/build/cyd/firmware.elf 0x400d1234 0x400d5678 ...
```
(or monitor with `-f esp32_exception_decoder`). Keep any single piece of loop work well under 30s.

**Don't** try to read the breadcrumbs from a hung device with `esptool dump_mem`: entering download mode cleared that RTC memory in testing. Let the watchdog reboot the device and read `[CRASHLOG]` instead.

## Automated device checks

| Tool | What it checks | Pass |
|---|---|---|
| `~/.platformio/penv/bin/python -I tools/device_check.py --cycles 10` | Resets the board N times over USB; per boot: WiFi, NTP, watchdog resets, panics, brownouts | `PASS`, `wdt=0` |
| `QRP_ADMIN_PW=<pw> tools/web_security_check.sh [host]` (default `qrpickle.local`) | Auth on all routes, no secrets in the API, crash payloads, path traversal, CSP | `fail=0` |
| `QRP_ADMIN_PW=<pw> node tools/webui_e2e/device_test.mjs <ip> <devtools-port>` | Web console in a real browser: admin password, profiles, backup/restore; restores the device afterwards | `fail=0` |
| `~/.platformio/penv/bin/python -I tools/serial_soak.py --hours 0.5` | Timestamped serial capture for rare freezes; echoes resets, panics, watchdog and `[CRASHLOG]` lines. Opening the port may reset the board once, so start it before opening the screen under test | `0 alert lines` |

The device's IP is printed at boot (`[Wi-Fi] Network Link Stable! ... IP:`); it can change with DHCP. The web password is masked in the log (`Web console login: admin / ****`); read it on the device's Network screen.

## Memory

- **Static RAM** (globals) and **heap** are separate. PlatformIO's "RAM %" does not show the static-RAM limit. The build guard (`scripts/check_size.py`) prints both and fails when less than `DRAM_MIN_HEAP` of the segment is left for the heap.
- For the biggest static users:
  ```bash
  PLATFORMIO_BUILD_FLAGS='-Wl,-Map,${BUILD_DIR}/firmware.map' pio run
  python3 -I tools/dram_report.py .pio/build/cyd/firmware.map
  ```
- After editing `include/lv_conf.h`, run `pio run -t clean` first, because LVGL isn't rebuilt otherwise.

## Static checks before committing

```bash
pio test -e native                                     # unit tests (host)
pio check -e cyd --severity=high --severity=medium     # cppcheck, expect "No defects found"
```
The `build-verify` skill (`.claude/skills/build-verify/`) runs the full checklist.

## Test-only builds

`-DQRP_TEST_CRASH_AT_BOOT` makes the firmware abort 3s after boot. It exists only to prove the OTA rollback guard (see `docs/RELEASING.md`). **Never release it.**

`-DQRP_TEST_NETLOCK_HOLD` holds the network lock for 45 s at 2 minutes (docs/TESTING.md). **Never release it.**
`-DQRP_TEST_BAD_FIRST_ADDR` puts an unreachable address (10.255.255.1) first in every DNS answer, so each connection must fall back to the next address (`[Net] host: 10.255.255.1 didn't answer, trying ...`). **Never release it.**

`-DQRP_STRESS` forces downloads far more often than normal (docs/TESTING.md, "Stress build"). **Never release it.**

`-DQRP_GPS_RAW` keeps the GPS module's last complete lines (`RAW_CAP` in `src/hw/gps.cpp`, a few seconds; noise and
over-long lines, which count as bad lines, aren't kept) and serves
them at `GET /api/debug/nmea` (Digest auth, plain text): `PLATFORMIO_BUILD_FLAGS=-DQRP_GPS_RAW tools/ota_upload.sh
qrpickle.local qrpickle-portable`, then `curl --digest -u admin:$QRP_ADMIN_PW http://qrpickle.local/api/debug/nmea`.
**Never release it.**

## GPS data (NMEA)

The module (NEO-M8N) sends text lines at 9600 baud, a full set every second. What it sends, recorded from the
portable CYD indoors (the test `test_nmea_real_m8n_second` in `test/test_parsers/nmea_tests.h` holds this second):

```
$GNRMC,052646.00,A,1255.27648,N,07735.93163,E,0.965,,241226,,,A,V*18
$GNVTG,,T,,M,0.965,N,1.788,K,A*31
$GNGGA,052646.00,1255.27648,N,07735.93163,E,1,05,1.59,905.3,M,-86.5,M,,*64
$GNGSA,A,3,03,08,02,27,17,,,,,,,,2.79,1.59,2.29,1*03
$GNGSA,A,3,,,,,,,,,,,,,2.79,1.59,2.29,2*0A
$GPGSV,4,1,14,01,13,149,,02,17,124,11,03,14,178,13,04,63,136,,0*66
$GPGSV,4,2,14,07,33,342,,08,52,060,34,09,79,325,,14,30,261,,0*6A
$GPGSV,4,3,14,16,00,043,,17,08,205,20,21,02,305,,22,13,243,,0*6C
$GPGSV,4,4,14,27,18,043,26,30,15,315,13,0*6D
$GLGSV,2,1,08,66,44,171,,67,68,301,,68,18,331,,77,24,008,,0*70
$GLGSV,2,2,08,78,31,308,,79,07,261,,87,16,086,,88,20,144,,0*7E
$GNGLL,1255.27648,N,07735.93163,E,052646.00,A,A*70
```

`src/hw/gps_nmea.h` (host-tested, fuzzed) reads them; every line must pass its checksum first (a failed one
counts as a bad line):

| Line | Read | Used for |
|---|---|---|
| `RMC` | valid (`A`), latitude, longitude, speed, course, UTC time and date | position, GPS time, movement |
| `GGA` | quality, satellites in use, HDOP (tenths, extra digits cut), altitude | the quality rules |
| `GSV` | per satellite: number, elevation, azimuth, signal (C/N0, dB-Hz) | the satellite list (GPS page, `/api/status`) |
| `TXT` | the receiver's version line | the boot log |
| `GSA`, `GLL`, `VTG` | ignored | |

`GSV` comes as one group per satellite system (`GP` GPS, `GL` GLONASS; others `GA`, `GB`/`BD`, `GQ`, `GI`), each
of up to 9 lines of 4 satellites; the line count and the satellite total open each line, and NMEA 4.10 adds a
signal ID after the satellites, which isn't a satellite. A group replaces only its own system's satellites; a
system silent for `GSV_FRESH_MS` is dropped; the list keeps `MAX_SATELLITES_IN_VIEW` across `MAX_GSV_SYSTEMS`
systems. Satellite numbers repeat across systems (GPS 1-32, GLONASS 65-96 here).

The quality rules (constants in `gps_nmea.h`; since v0.4.2 QRPickle trusts the receiver's own fix, as other GPS
projects do: the receiver already weighs signal strength): a **usable position** (`position_usable`: the display, grid
square and location lookups) is the receiver's fix: a valid RMC and a GGA within `QUIET_MS`, quality 1 or 2, at least
`POSITION_MIN_SATELLITES` in use. The strict **fix** (`fix`: the APRS beacon, SD traces, movement) also needs HDOP at
most `FIX_MAX_HDOP10`. The recorded second above is both (5 satellites, HDOP 1.59). **Movement** (the SD trace, a
moving station) also needs `MOTION_MIN_SATELLITES` in use (`src/services/gps_motion.h`): with fewer, under a weak sky,
the receiver reports a speed and a position jump that agree, and a box that never moved wrote a trace (2026-12-24, the
patch in the box: 4-5 satellites, none at 30 dB-Hz).

The SD trace (`/qrpickle/gps_trace.csv`, the previous one `gps_trace.1.csv`, each at most `MAX_FILE_BYTES`) has one
line per point: `uptime_s,utc,lat,lon,grid,speed_kn,course_deg` (speed and course -1.0 when unknown). Trips
(`src/services/gps_trips.h`, the GPS screen and the web console alike) split where the UTC goes back or pauses more
than `TRIP_GAP_S`; points without UTC and a last line without its newline (a write cut off) are left out.

Without a fix (`src/services/location_source.h`, `gps_last.h`): lookups and screens use this start's last GPS
position (the last valid RMC, whatever its quality), else the last strict fix saved by an earlier start (saved after
moving `SAVE_MIN_KM` from the last save; a factory reset erases it), else the configured grid or latitude/longitude
(the **GPS fallback** setting chooses). With Position from = GPS the APRS
beacon never sends the configured position: the live strict fix, else this start's last strict fix if it wasn't
moving then and is at most `BEACON_LAST_FIX_MAX_S` old, else no beacon (an edition or board without a GPS uses the
configured position) (`/api/status` → `links.aprs_beacon_waiting`).

## TLS error codes

Since v0.3.7 the firmware shows a failed HTTPS connection as mbedTLS's error code, for example
`TLS -0x2700` on the Cloud OTA screen or `[Space] Connect failed: ...; TLS -0x7F00` in the log (the error
texts are left out of the firmware: 16 KB of flash). Look the code up below. A code can be the sum of two:
a high-level part (SSL, X509, PK: `-0x1000` and above) and a low-level part (below `-0x1000`, e.g. the
network or a cipher); `-0x2762`, for example, is `-0x2700` plus `-0x0062`. The most common ones:
`-0x0001` (shown as "connect failed or timed out") is not mbedTLS's: Arduino's TLS client returns it when
the connection or the handshake's wait fails or times out; `-0x7F00` out of memory (docs/MEMORY.md),
`-0x2700` certificate verification failed (the clock, or the CA list), `-0x0050` connection reset.

<!-- BEGIN generated: tls-errors (scripts/gen_tls_errors.py from mbedTLS's headers) -->
| Code | Name (`MBEDTLS_ERR_…`) | Meaning |
|---|---|---|
| -0x0001 | ERROR_GENERIC_ERROR | Generic error |
| -0x0002 | MPI_FILE_IO_ERROR | An error occurred while reading from or writing to a file. |
| -0x0003 | HMAC_DRBG_REQUEST_TOO_BIG | Too many random requested in single call. |
| -0x0004 | MPI_BAD_INPUT_DATA | Bad input parameters to function. |
| -0x0005 | HMAC_DRBG_INPUT_TOO_BIG | Input too large (Entropy + additional). |
| -0x0006 | MPI_INVALID_CHARACTER | There is an invalid character in the digit string. |
| -0x0007 | HMAC_DRBG_FILE_IO_ERROR | Read/write error in file. |
| -0x0008 | MPI_BUFFER_TOO_SMALL | The buffer is too small to write to. |
| -0x0009 | HMAC_DRBG_ENTROPY_SOURCE_FAILED | The entropy source failed. |
| -0x000A | MPI_NEGATIVE_VALUE | The input arguments are negative or result in illegal output. |
| -0x000B | OID_BUF_TOO_SMALL | output buffer is too small |
| -0x000C | MPI_DIVISION_BY_ZERO | The input argument for division is zero, which is not allowed. |
| -0x000D | CCM_BAD_INPUT | Bad input parameters to the function. |
| -0x000E | MPI_NOT_ACCEPTABLE | The input arguments are not acceptable. |
| -0x000F | CCM_AUTH_FAILED | Authenticated decryption failed. |
| -0x0010 | MPI_ALLOC_FAILED | Memory allocation failed. |
| -0x0011 | LMS_BAD_INPUT_DATA | Bad data has been input to an LMS function |
| -0x0012 | GCM_AUTH_FAILED | Authenticated decryption failed. |
| -0x0013 | LMS_OUT_OF_PRIVATE_KEYS | Specified LMS key has utilised all of its private keys |
| -0x0014 | GCM_BAD_INPUT | Bad input parameters to function. |
| -0x0015 | LMS_VERIFY_FAILED | LMS signature verification failed |
| -0x0016 | GCM_BUFFER_TOO_SMALL | An output buffer is too small. |
| -0x0017 | LMS_ALLOC_FAILED | LMS failed to allocate space for a private key |
| -0x0019 | LMS_BUFFER_TOO_SMALL | Input/output buffer is too small to contain requited data |
| -0x001C | THREADING_BAD_INPUT_DATA | Bad input parameters to function. |
| -0x001E | THREADING_MUTEX_ERROR | Locking / unlocking / free failed with error code. |
| -0x0020 | AES_INVALID_KEY_LENGTH | Invalid key length. |
| -0x0021 | AES_BAD_INPUT_DATA | Invalid input data. |
| -0x0022 | AES_INVALID_INPUT_LENGTH | Invalid data input length. |
| -0x0024 | CAMELLIA_BAD_INPUT_DATA | Bad input data. |
| -0x0026 | CAMELLIA_INVALID_INPUT_LENGTH | Invalid data input length. |
| -0x002A | BASE64_BUFFER_TOO_SMALL | Output buffer too small. |
| -0x002C | BASE64_INVALID_CHARACTER | Invalid character in input. |
| -0x002E | OID_NOT_FOUND | OID is not found. |
| -0x0032 | DES_INVALID_INPUT_LENGTH | The data input has an invalid length. |
| -0x0034 | CTR_DRBG_ENTROPY_SOURCE_FAILED | The entropy source failed. |
| -0x0036 | CTR_DRBG_REQUEST_TOO_BIG | The requested random buffer length is too big. |
| -0x0038 | CTR_DRBG_INPUT_TOO_BIG | The input (entropy + additional data) is too large. |
| -0x003A | CTR_DRBG_FILE_IO_ERROR | Read or write error in file. |
| -0x003C | ENTROPY_SOURCE_FAILED | Critical entropy source failure. |
| -0x003D | ENTROPY_NO_STRONG_SOURCE | No strong sources have been added to poll. |
| -0x003E | ENTROPY_MAX_SOURCES | No more sources can be added. |
| -0x003F | ENTROPY_FILE_IO_ERROR | Read/write error in file. |
| -0x0040 | ENTROPY_NO_SOURCES_DEFINED | No sources have been added to poll. |
| -0x0042 | NET_SOCKET_FAILED | Failed to open a socket. |
| -0x0043 | NET_BUFFER_TOO_SMALL | Buffer is too small to hold the data. |
| -0x0044 | NET_CONNECT_FAILED | The connection to the given server / port failed. |
| -0x0045 | NET_INVALID_CONTEXT | The context is invalid, eg because it was free()ed. |
| -0x0046 | NET_BIND_FAILED | Binding of the socket failed. |
| -0x0047 | NET_POLL_FAILED | Polling the net context failed. |
| -0x0048 | NET_LISTEN_FAILED | Could not listen on the socket. |
| -0x0049 | NET_BAD_INPUT_DATA | Input invalid. |
| -0x004A | NET_ACCEPT_FAILED | Could not accept the incoming connection. |
| -0x004C | NET_RECV_FAILED | Reading information from the socket failed. |
| -0x004E | NET_SEND_FAILED | Sending information through the socket failed. |
| -0x0050 | NET_CONN_RESET | Connection was reset by peer. |
| -0x0051 | CHACHA20_BAD_INPUT_DATA | Invalid input parameter(s). |
| -0x0052 | NET_UNKNOWN_HOST | Failed to get an IP address for the given hostname. |
| -0x0054 | CHACHAPOLY_BAD_STATE | The requested operation is not permitted in the current state. |
| -0x0056 | CHACHAPOLY_AUTH_FAILED | Authenticated decryption failed: data was not authentic. |
| -0x0057 | POLY1305_BAD_INPUT_DATA | Invalid input parameter(s). |
| -0x005C | ARIA_BAD_INPUT_DATA | Bad input data. |
| -0x005E | ARIA_INVALID_INPUT_LENGTH | Invalid data input length. |
| -0x0060 | ASN1_OUT_OF_DATA | Out of data when parsing an ASN1 data structure. |
| -0x0062 | ASN1_UNEXPECTED_TAG | ASN1 tag was of an unexpected value. |
| -0x0064 | ASN1_INVALID_LENGTH | Error when trying to determine the length or invalid length. |
| -0x0066 | ASN1_LENGTH_MISMATCH | Actual length differs from expected length. |
| -0x0068 | ASN1_INVALID_DATA | Data is invalid. |
| -0x006A | ASN1_ALLOC_FAILED | Memory allocation failed |
| -0x006C | ASN1_BUF_TOO_SMALL | Buffer too small when writing ASN.1 data structure. |
| -0x006E | ERROR_CORRUPTION_DETECTED | This is a bug in the library |
| -0x0070 | PLATFORM_HW_ACCEL_FAILED | Hardware accelerator failed |
| -0x0072 | PLATFORM_FEATURE_UNSUPPORTED | The requested feature is not supported by the platform |
| -0x0073 | SHA1_BAD_INPUT_DATA | SHA-1 input data was malformed. |
| -0x0074 | SHA256_BAD_INPUT_DATA | SHA-256 input data was malformed. |
| -0x0075 | SHA512_BAD_INPUT_DATA | SHA-512 input data was malformed. |
| -0x0076 | SHA3_BAD_INPUT_DATA | SHA-3 input data was malformed. |
| -0x1080 | PEM_NO_HEADER_FOOTER_PRESENT | No PEM header or footer found. |
| -0x1100 | PEM_INVALID_DATA | PEM string is not as expected. |
| -0x1180 | PEM_ALLOC_FAILED | Failed to allocate memory. |
| -0x1200 | PEM_INVALID_ENC_IV | RSA IV is not in hex-format. |
| -0x1280 | PEM_UNKNOWN_ENC_ALG | Unsupported key encryption algorithm. |
| -0x1300 | PEM_PASSWORD_REQUIRED | Private key password can't be empty. |
| -0x1380 | PEM_PASSWORD_MISMATCH | Given private key password does not allow for correct decryption. |
| -0x1400 | PEM_FEATURE_UNAVAILABLE | Unavailable feature, e.g. hashing/encryption combination. |
| -0x1480 | PEM_BAD_INPUT_DATA | Bad input parameters to function. |
| -0x1E00 | PKCS12_PASSWORD_MISMATCH | Given private key password does not allow for correct decryption. |
| -0x1E80 | PKCS12_PBE_INVALID_FORMAT | PBE ASN.1 data not as expected. |
| -0x1F00 | PKCS12_FEATURE_UNAVAILABLE | Feature not available, e.g. unsupported encryption scheme. |
| -0x1F80 | PKCS12_BAD_INPUT_DATA | Bad input parameters to function. |
| -0x2080 | X509_FEATURE_UNAVAILABLE | Unavailable feature, e.g. RSA hashing/encryption combination. |
| -0x2100 | X509_UNKNOWN_OID | Requested OID is unknown. |
| -0x2180 | X509_INVALID_FORMAT | The CRT/CRL/CSR format is invalid, e.g. different type expected. |
| -0x2200 | X509_INVALID_VERSION | The CRT/CRL/CSR version element is invalid. |
| -0x2280 | X509_INVALID_SERIAL | The serial tag or value is invalid. |
| -0x2300 | X509_INVALID_ALG | The algorithm tag or value is invalid. |
| -0x2380 | X509_INVALID_NAME | The name tag or value is invalid. |
| -0x2400 | X509_INVALID_DATE | The date tag or value is invalid. |
| -0x2480 | X509_INVALID_SIGNATURE | The signature tag or value invalid. |
| -0x2500 | X509_INVALID_EXTENSIONS | The extension tag or value is invalid. |
| -0x2580 | X509_UNKNOWN_VERSION | CRT/CRL/CSR has an unsupported version number. |
| -0x2600 | X509_UNKNOWN_SIG_ALG | Signature algorithm (oid) is unsupported. |
| -0x2680 | X509_SIG_MISMATCH | Signature algorithms do not match. (see \c ::mbedtls_x509_crt sig_oid) |
| -0x2700 | X509_CERT_VERIFY_FAILED | Certificate verification failed, e.g. CRL, CA or signature check failed. |
| -0x2780 | X509_CERT_UNKNOWN_FORMAT | Format not recognized as DER or PEM. |
| -0x2800 | X509_BAD_INPUT_DATA | Input invalid. |
| -0x2880 | X509_ALLOC_FAILED | Allocation of memory failed. |
| -0x2900 | X509_FILE_IO_ERROR | Read/write of file failed. |
| -0x2980 | X509_BUFFER_TOO_SMALL | Destination buffer is too small. |
| -0x2E00 | PKCS5_PASSWORD_MISMATCH | Given private key password does not allow for correct decryption. |
| -0x2E80 | PKCS5_FEATURE_UNAVAILABLE | Requested encryption or digest alg not available. |
| -0x2F00 | PKCS5_INVALID_FORMAT | Unexpected ASN.1 data. |
| -0x2F80 | PKCS5_BAD_INPUT_DATA | Bad input parameters to function. |
| -0x3000 | X509_FATAL_ERROR | A fatal error occurred, eg the chain is too long or the vrfy callback failed. |
| -0x3080 | DHM_BAD_INPUT_DATA | Bad input parameters. |
| -0x3100 | DHM_READ_PARAMS_FAILED | Reading of the DHM parameters failed. |
| -0x3180 | DHM_MAKE_PARAMS_FAILED | Making of the DHM parameters failed. |
| -0x3200 | DHM_READ_PUBLIC_FAILED | Reading of the public values failed. |
| -0x3280 | DHM_MAKE_PUBLIC_FAILED | Making of the public value failed. |
| -0x3300 | DHM_CALC_SECRET_FAILED | Calculation of the DHM secret failed. |
| -0x3380 | DHM_INVALID_FORMAT | The ASN.1 data is not formatted correctly. |
| -0x3400 | DHM_ALLOC_FAILED | Allocation of memory failed. |
| -0x3480 | DHM_FILE_IO_ERROR | Read or write of file failed. |
| -0x3580 | DHM_SET_GROUP_FAILED | Setting the modulus and generator failed. |
| -0x3880 | PK_BUFFER_TOO_SMALL | The output buffer is too small. |
| -0x3900 | PK_SIG_LEN_MISMATCH | The buffer contains a valid signature followed by more data. |
| -0x3980 | PK_FEATURE_UNAVAILABLE | Unavailable feature, e.g. RSA disabled for RSA key. |
| -0x3A00 | PK_UNKNOWN_NAMED_CURVE | Elliptic curve is unsupported (only NIST curves are supported). |
| -0x3A80 | PK_INVALID_ALG | The algorithm tag or value is invalid. |
| -0x3B00 | PK_INVALID_PUBKEY | The pubkey tag or value is invalid (only RSA and EC are supported). |
| -0x3B80 | PK_PASSWORD_MISMATCH | Given private key password does not allow for correct decryption. |
| -0x3C00 | PK_PASSWORD_REQUIRED | Private key password can't be empty. |
| -0x3C80 | PK_UNKNOWN_PK_ALG | Key algorithm is unsupported (only RSA and EC are supported). |
| -0x3D00 | PK_KEY_INVALID_FORMAT | Invalid key tag or value. |
| -0x3D80 | PK_KEY_INVALID_VERSION | Unsupported key version |
| -0x3E00 | PK_FILE_IO_ERROR | Read/write of file failed. |
| -0x3E80 | PK_BAD_INPUT_DATA | Bad input parameters to function. |
| -0x3F00 | PK_TYPE_MISMATCH | Type mismatch, eg attempt to encrypt with an ECDSA key |
| -0x3F80 | PK_ALLOC_FAILED | Memory allocation failed. |
| -0x4080 | RSA_BAD_INPUT_DATA | Bad input parameters to function. |
| -0x4100 | RSA_INVALID_PADDING | Input data contains invalid padding and is rejected. |
| -0x4180 | RSA_KEY_GEN_FAILED | Something failed during generation of a key. |
| -0x4200 | RSA_KEY_CHECK_FAILED | Key failed to pass the validity check of the library. |
| -0x4280 | RSA_PUBLIC_FAILED | The public key operation failed. |
| -0x4300 | RSA_PRIVATE_FAILED | The private key operation failed. |
| -0x4380 | RSA_VERIFY_FAILED | The PKCS#1 verification failed. |
| -0x4400 | RSA_OUTPUT_TOO_LARGE | The output buffer for decryption is not large enough. |
| -0x4480 | RSA_RNG_FAILED | The random generator failed to generate non-zeros. |
| -0x4B00 | ECP_IN_PROGRESS | Operation in progress, call again with the same parameters to continue. |
| -0x4C00 | ECP_SIG_LEN_MISMATCH | The buffer contains a valid signature followed by more data. |
| -0x4C80 | ECP_INVALID_KEY | Invalid private or public key. |
| -0x4D00 | ECP_RANDOM_FAILED | Generation of random value, such as ephemeral key, failed. |
| -0x4D80 | ECP_ALLOC_FAILED | Memory allocation failed. |
| -0x4E00 | ECP_VERIFY_FAILED | The signature is not valid. |
| -0x4E80 | ECP_FEATURE_UNAVAILABLE | The requested feature is not available, for example, the requested curve is not supported. |
| -0x4F00 | ECP_BUFFER_TOO_SMALL | The buffer is too small to write to. |
| -0x4F80 | ECP_BAD_INPUT_DATA | Bad input parameters to function. |
| -0x5080 | MD_FEATURE_UNAVAILABLE | The selected feature is not available. |
| -0x5100 | MD_BAD_INPUT_DATA | Bad input parameters to function. |
| -0x5180 | MD_ALLOC_FAILED | Failed to allocate memory. |
| -0x5200 | MD_FILE_IO_ERROR | Opening or reading of file failed. |
| -0x5300 | PKCS7_INVALID_FORMAT | The format is invalid, e.g. different type expected. |
| -0x5380 | PKCS7_FEATURE_UNAVAILABLE | Unavailable feature, e.g. anything other than signed data. |
| -0x5400 | PKCS7_INVALID_VERSION | The PKCS #7 version element is invalid or cannot be parsed. |
| -0x5480 | PKCS7_INVALID_CONTENT_INFO | The PKCS #7 content info is invalid or cannot be parsed. |
| -0x5500 | PKCS7_INVALID_ALG | The algorithm tag or value is invalid or cannot be parsed. |
| -0x5580 | PKCS7_INVALID_CERT | The certificate tag or value is invalid or cannot be parsed. |
| -0x5600 | PKCS7_INVALID_SIGNATURE | Error parsing the signature |
| -0x5680 | PKCS7_INVALID_SIGNER_INFO | Error parsing the signer's info |
| -0x5700 | PKCS7_BAD_INPUT_DATA | Input invalid. |
| -0x5780 | PKCS7_ALLOC_FAILED | Allocation of memory failed. |
| -0x5800 | PKCS7_VERIFY_FAIL | Verification Failed |
| -0x5880 | PKCS7_CERT_DATE_INVALID | The PKCS #7 date issued/expired dates are invalid |
| -0x5D80 | SSL_CERTIFICATE_VERIFICATION_WITHOUT_HOSTNAME | Attempt to verify a certificate without an expected hostname. This is usually insecure. In TLS clients, when a client authenticates a server through its certificate, the client normally checks three things: - the certificate chain must be valid; - the chain must start from a trusted CA; - the certificate must cover the server name that is expected by the client. Omitting any of these checks is generally insecure, and can allow a malicious server to impersonate a legitimate server. The third check may be safely skipped in some unusual scenarios, such as networks where eavesdropping is a risk but not active attacks, or a private PKI where the client equally trusts all servers that are accredited by the root CA. You should call mbedtls_ssl_set_hostname() with the expected server name before starting a TLS handshake on a client (unless the client is set up to only use PSK-based authentication, which does not rely on the host name). If you have determined that server name verification is not required for security in your scenario, call mbedtls_ssl_set_hostname() with \p NULL as the server name. This error is raised if all of the following conditions are met: - A TLS client is configured with the authentication mode #MBEDTLS_SSL_VERIFY_REQUIRED (default). - Certificate authentication is enabled. - The client does not call mbedtls_ssl_set_hostname(). - The configuration option #MBEDTLS_SSL_CLI_ALLOW_WEAK_CERTIFICATE_VERIFICATION_WITHOUT_HOSTNAME is not enabled. |
| -0x5E80 | SSL_BAD_CONFIG | Invalid value in SSL config |
| -0x5F00 | SSL_VERSION_MISMATCH | An operation failed due to an unexpected version or configuration. |
| -0x5F80 | HKDF_BAD_INPUT_DATA | Bad input parameters to function. |
| -0x6000 | SSL_UNEXPECTED_CID | An encrypted DTLS-frame with an unexpected CID was received. |
| -0x6080 | CIPHER_FEATURE_UNAVAILABLE | The selected feature is not available. |
| -0x6100 | CIPHER_BAD_INPUT_DATA | Bad input parameters. |
| -0x6180 | CIPHER_ALLOC_FAILED | Failed to allocate memory. |
| -0x6200 | CIPHER_INVALID_PADDING | Input data contains invalid padding and is rejected. |
| -0x6280 | CIPHER_FULL_BLOCK_EXPECTED | Decryption of block requires a full block. |
| -0x6300 | CIPHER_AUTH_FAILED | Authentication failed (for AEAD modes). |
| -0x6380 | CIPHER_INVALID_CONTEXT | The context is invalid. For example, because it was freed. |
| -0x6480 | SSL_EARLY_MESSAGE | Internal-only message signaling that a message arrived early. |
| -0x6500 | SSL_ASYNC_IN_PROGRESS | The asynchronous operation is not completed yet. |
| -0x6580 | SSL_CONTINUE_PROCESSING | Internal-only message signaling that further message-processing should be done |
| -0x6600 | SSL_ILLEGAL_PARAMETER | A field in a message was incorrect or inconsistent with other fields. |
| -0x6680 | SSL_NON_FATAL | The alert message received indicates a non-fatal error. |
| -0x6700 | SSL_UNEXPECTED_RECORD | Record header looks valid but is not expected. |
| -0x6780 | SSL_CLIENT_RECONNECT | The client initiated a reconnect from the same port. |
| -0x6800 | SSL_TIMEOUT | The operation timed out. |
| -0x6880 | SSL_WANT_WRITE | Connection requires a write call. |
| -0x6900 | SSL_WANT_READ | No data of requested type currently available on underlying transport. |
| -0x6A00 | SSL_BUFFER_TOO_SMALL | A buffer is too small to receive or write a message |
| -0x6A80 | SSL_HELLO_VERIFY_REQUIRED | DTLS client must retry for hello verification |
| -0x6B00 | SSL_WAITING_SERVER_HELLO_RENEGO | Unexpected message at ServerHello in renegotiation. |
| -0x6B80 | SSL_COUNTER_WRAPPING | A counter would wrap (eg, too many messages exchanged). |
| -0x6C00 | SSL_INTERNAL_ERROR | Internal error (eg, unexpected failure in lower-level module) |
| -0x6C80 | SSL_UNKNOWN_IDENTITY | Unknown identity received (eg, PSK identity) |
| -0x6D00 | SSL_PK_TYPE_MISMATCH | Public key type mismatch (eg, asked for RSA key exchange and presented EC key) |
| -0x6D80 | SSL_SESSION_TICKET_EXPIRED | Session ticket has expired. |
| -0x6E00 | SSL_HANDSHAKE_FAILURE | The handshake negotiation failed. |
| -0x6E80 | SSL_BAD_PROTOCOL_VERSION | Handshake protocol not within min/max boundaries |
| -0x6F80 | SSL_HW_ACCEL_FALLTHROUGH | Hardware acceleration function skipped / left alone data |
| -0x7000 | SSL_CRYPTO_IN_PROGRESS | A cryptographic operation is in progress. Try again later. |
| -0x7080 | SSL_FEATURE_UNAVAILABLE | The requested feature is not available. |
| -0x7100 | SSL_BAD_INPUT_DATA | Bad input parameters to function. |
| -0x7180 | SSL_INVALID_MAC | Verification of the message MAC failed. |
| -0x7200 | SSL_INVALID_RECORD | An invalid SSL record was received. |
| -0x7280 | SSL_CONN_EOF | The connection indicated an EOF. |
| -0x7300 | SSL_DECODE_ERROR | A message could not be parsed due to a syntactic error. |
| -0x7400 | SSL_NO_RNG | No RNG was provided to the SSL module. |
| -0x7480 | SSL_NO_CLIENT_CERTIFICATE | No client certification received from the client, but required by the authentication mode. |
| -0x7500 | SSL_UNSUPPORTED_EXTENSION | Client received an extended server hello containing an unsupported extension |
| -0x7580 | SSL_NO_APPLICATION_PROTOCOL | No ALPN protocols supported that the client advertises |
| -0x7600 | SSL_PRIVATE_KEY_REQUIRED | The own private key or pre-shared key is not set, but needed. |
| -0x7680 | SSL_CA_CHAIN_REQUIRED | No CA Chain is set, but required to operate. |
| -0x7700 | SSL_UNEXPECTED_MESSAGE | An unexpected message was received from our peer. |
| -0x7780 | SSL_FATAL_ALERT_MESSAGE | A fatal alert message was received from our peer. |
| -0x7800 | SSL_UNRECOGNIZED_NAME | No server could be identified matching the client's SNI. |
| -0x7880 | SSL_PEER_CLOSE_NOTIFY | The peer notified us that the connection is going to be closed. |
| -0x7A00 | SSL_BAD_CERTIFICATE | Processing of the Certificate handshake message failed. |
| -0x7B00 | SSL_RECEIVED_NEW_SESSION_TICKET | A TLS 1.3 NewSessionTicket message has been received. |
| -0x7B80 | SSL_CANNOT_READ_EARLY_DATA | Not possible to read early data |
| -0x7C00 | SSL_RECEIVED_EARLY_DATA | Early data has been received as part of an on-going handshake. This error code can be returned only on server side if and only if early data has been enabled by means of the mbedtls_ssl_conf_early_data() API. This error code can then be returned by mbedtls_ssl_handshake(), mbedtls_ssl_handshake_step(), mbedtls_ssl_read() or mbedtls_ssl_write() if early data has been received as part of the handshake sequence they triggered. To read the early data, call mbedtls_ssl_read_early_data(). |
| -0x7C80 | SSL_CANNOT_WRITE_EARLY_DATA | Not possible to write early data |
| -0x7E80 | SSL_CACHE_ENTRY_NOT_FOUND | Cache entry not found |
| -0x7F00 | SSL_ALLOC_FAILED | Memory allocation failed |
| -0x7F80 | SSL_HW_ACCEL_FAILED | Hardware acceleration function returned with error |
<!-- END generated: tls-errors -->
