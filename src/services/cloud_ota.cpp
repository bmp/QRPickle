#include "sources.h"
#include "tls_error.h"
#include "fresh_registry.h"
#include "net_lock.h"
#include "../core/mem_stats.h"
#include "ota_ca_certs.h"
#include "../core/crashlog.h"
#include "cloud_ota.h"
#include "../core/image_marker.h"
#include "ota_manager.h"
#include "version.h"
#include "hamalert_manager.h"
#include "aprs_manager.h"
#include "two_step_tls.h"
#include <WiFi.h>
#include "../core/metadata.h"
#include <WiFiClientSecure.h>
#include "safe_client.h"
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Update.h>
#include <atomic>
#include <new>
#include <mbedtls/sha256.h>
#include <esp_heap_caps.h>
#include <time.h>
#include "../core/edition_gen.h"
#if QRP_HAS(CLOUD_OTA)

namespace services {
    namespace cloud_ota {

        static ReleaseInfo cached_info = {false, "", "", "", "", false};
        static std::atomic<bool> check_running{false};
        static std::atomic<bool> is_flashing_active{false};
        static bool check_complete = false;
        static std::atomic<bool> last_ok{false};
        static std::atomic<uint32_t> last_check_ms{0};  // when the last check finished (0 = none yet)
        static char last_error[96] = "";  // why the last check failed ("" = it didn't)

        // Where CI publishes ota.json + firmware.bin: https://<owner>.github.io/<repo>/ota/<edition>/ (derived from
        // meta::GITHUB_REPO; since v0.4, one channel per edition). ota/ota.json stays the last v0.3 release: v0.3
        // CYDs read it and have layout A, which a v0.4 image doesn't fit (make_pages_site.py). GitHub's release download host is not reachable with
        // this mbedTLS (review 2.9). Test builds may override with -DQRP_OTA_BASE_URL=\"http://...\".
        static String base_url() {
#ifdef QRP_OTA_BASE_URL
            return String(QRP_OTA_BASE_URL);
#else
            String repo(meta::GITHUB_REPO);
            int slash = repo.indexOf('/');
            return "https://" + repo.substring(0, slash) + ".github.io/" + repo.substring(slash + 1) + "/ota/" +
                   meta::FW_EDITION_ID + "/";
#endif
        }

        // HTTPS with certificate verification against OTA_CA_BUNDLE (review 2.11), on top of the
        // mandatory SHA-256: verified outside the TLS handshake (two_step_tls.h), which failed for
        // memory inside it. Verification needs >= 12 KB of task stack (see the task sizes below).
        // Plain http only in test builds (QRP_OTA_BASE_URL).
        struct Transport {
            SafeClient plain;  // thread-safe DNS (safe_client.h)
            TwoStepTlsClient tls{OTA_CA_BUNDLE};
            WiFiClient& for_url(const String& url) {
                if (url.startsWith("http://")) return plain;
                return tls;
            }
            // Why a HTTPS connection failed: the verification's reason, else mbedTLS' error.
            String tls_error() {
                if (tls.verify_error()[0]) return String(tls.verify_error());
                char unused[2], buf[48];  // lastError() also writes mbedTLS's (now empty) text
                tls_error_text(tls.lastError(unused, sizeof(unused)), buf, sizeof(buf));
                return String(buf);
            }
        };

        static bool valid_sha(const char* s) {
            if (strlen(s) != 64) return false;
            for (const char* p = s; *p; p++) if (!isxdigit((unsigned char)*p)) return false;
            return true;
        }

        static void fetch_ota_json() {
            int attempts = 0;
            while (WiFi.status() != WL_CONNECTED && attempts < 30) {
                vTaskDelay(1000 / portTICK_PERIOD_MS);
                attempts++;
            }
            if (WiFi.status() != WL_CONNECTED) return;
            if (image_marker::on_wrong_layout()) {  // no image on this channel would be taken: say why instead
                snprintf(last_error, sizeof(last_error), "%s", "this CYD has the old flash layout: install over USB once");
                last_check_ms = millis();
                return;
            }
            // Certificate verification needs the date: at boot WiFi comes up before NTP has set the
            // clock, and a handshake started then fails ("X509 - Certificate verification failed").
            for (int i = 0; i < 30 && time(nullptr) < 1700000000; i++) vTaskDelay(1000 / portTICK_PERIOD_MS);
            if (time(nullptr) < 1700000000) {
                Serial.println("[OTA] Update check skipped: clock not set (NTP)");
                return;
            }

            NetLock lock;
            if (!lock.held() || !tls_heap_ready("Update check")) return;
            const String url = base_url() + "ota.json";
            Transport t;
            HTTPClient http;
            crashlog::mark(crashlog::SLOT_GH_OTA, 2); http.begin(t.for_url(url), url);
            // <owner>.github.io answers 301 when the owner's user site has a custom domain
            // (bmp.github.io -> bharathpalavalli.com); v0.2.0 failed its check on that.
            http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
            http.setRedirectLimit(3);
            http.setTimeout(15000);
            crashlog::mark(crashlog::SLOT_GH_OTA, 3); int code = http.GET();
            if (code != HTTP_CODE_OK) {
                Serial.printf("[OTA] %s -> HTTP %d (%s; %s), largest 8-bit block %u B, free %u B (min %u B)\n",
                              url.c_str(), code, http.errorToString(code).c_str(), t.tls_error().c_str(),
                              (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT),
                              (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT),
                              (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT));
                snprintf(last_error, sizeof(last_error), "HTTP %d (%s); %s", code, http.errorToString(code).c_str(),
                         t.tls_error().c_str());
            } else {
                crashlog::mark(crashlog::SLOT_GH_OTA, 4);
                JsonDocument doc;
                DeserializationError err = deserializeJson(doc, http.getStream());
                if (err) {
                    Serial.printf("[OTA] ota.json parse error: %s\n", err.c_str());
                } else {
                    ReleaseInfo info = {false, "", "", "", "", false};
                    strncpy(info.latest_version, doc["version"] | "", sizeof(info.latest_version) - 1);
                    strncpy(info.release_notes, doc["notes"] | "No release notes provided.", sizeof(info.release_notes) - 1);
                    strncpy(info.sha256, doc["sha256"] | "", sizeof(info.sha256) - 1);
                    for (char* p = info.sha256; *p; p++) *p = tolower((unsigned char)*p);
                    String fw = base_url() + (doc["firmware"] | "firmware.bin");
                    strncpy(info.firmware_url, fw.c_str(), sizeof(info.firmware_url) - 1);
                    // Only newer releases with a valid hash, of this edition, are offered (reviews 2.4, 2.7; final
                    // review 2026-12-11: another edition's image is refused after the download, with a restart).
                    info.other_edition = !ota_for_edition(doc["edition"] | "", meta::FW_EDITION_ID, QRP_DEFAULT_EDITION_ID);
                    info.update_available = info.latest_version[0] && valid_sha(info.sha256) && !info.other_edition &&
                                            compare_versions(info.latest_version, meta::FW_VERSION) > 0;
                    cached_info = info;
                }
            }
            crashlog::mark(crashlog::SLOT_GH_OTA, 5); http.end();
            // Only a successful check is final; a failed one (often heap) is retried by the UI timer.
            crashlog::mark(crashlog::SLOT_GH_OTA, 6);
            check_complete = cached_info.latest_version[0] != '\0';
            last_ok = code == HTTP_CODE_OK && check_complete;
            if (last_ok) last_error[0] = '\0';
            last_check_ms = millis();
        }

        // HamAlert/APRS stay connected during the check (their reconnects split the heap; v0.2.8);
        // the TLS heap gate in fetch_ota_json() postpones the check when memory is short.
        static void background_check_task(void*) {
            {
                mem_stats::job_begin("ota_check");
                fetch_ota_json();
                mem_stats::job_end();
            }
            if (cached_info.latest_version[0]) fresh::ok(fresh::OTA_CHECK);
            else fresh::fail(fresh::OTA_CHECK);
            Serial.printf("[OTA] Update check %s (latest: %s, local: %s)\n",
                          cached_info.latest_version[0] ? "OK" : "FAILED",
                          cached_info.latest_version[0] ? cached_info.latest_version : "-", meta::FW_VERSION);
            check_running = false;
            mem_stats::note_stack(mem_stats::STK_OTA_CHECK);
            vTaskDelete(NULL);
        }

        // scheduled: wait for a free network (net_lock_busy()); a manual check starts at once.
        static bool spawn_check(bool scheduled) {
            if (scheduled && net_lock_busy()) return false;
            bool expected = false;
            if (is_flashing_active || !check_running.compare_exchange_strong(expected, true)) return false;
            // 9 KB: 12 KB left 5.8 KB unused (v0.2.8 stress run); 8 KB overflowed before v0.2.6 moved
            // certificate verification out of the TLS handshake, so keep a wider margin here.
            if (xTaskCreatePinnedToCore(background_check_task, "gh_ota_check", jobs::job_stack(jobs::OTA_CHECK), NULL, 1, NULL, 0) != pdPASS) {
                check_running = false;
                return false;
            }
            return true;
        }

        bool start_background_check() { return !check_complete && spawn_check(true); }

        void force_update_check() {
            if (WiFi.status() == WL_CONNECTED) spawn_check(false);
        }

        bool is_update_available() { return cached_info.update_available; }
        bool is_check_running() { return check_running; }
        bool is_check_complete() { return check_complete; }
        bool last_check_ok() { return last_ok; }
        const char* last_check_error() { return last_error; }
        uint32_t last_check_age_s() { return last_check_ms ? (millis() - last_check_ms) / 1000 : 0; }
        ReleaseInfo get_release_info() { return cached_info; }

        // On any failure the main loop is parked in the OTA lockdown with services stopped,
        // so a restart is the only way back to a working device (review 2.3).
        static void fail_and_restart(const char* why) {
            Serial.printf("[OTA Worker] FAILED: %s. Restarting in 3 s...\n", why);
            if (Update.isRunning()) Update.abort();
            vTaskDelay(pdMS_TO_TICKS(3000));
            ESP.restart();
        }

        static void ota_worker_task(void*) {
            vTaskDelay(200 / portTICK_PERIOD_MS);

            if (!valid_sha(cached_info.sha256)) fail_and_restart("ota.json has no valid sha256");

            NetLock lock(60000);  // whole download; other services are stopped by the lockdown
            if (!lock.held()) fail_and_restart("network busy");
            // The updater's 4 KB write buffer first: with the HTTPS session open the heap had no
            // 4 KB left and Update.begin() failed ("malloc failed", reported as "No Error").
            if (!Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH)) fail_and_restart("no memory for the updater");
            // The image's marker is checked from its first bytes before anything is written (image_marker.h).
            ota_manager::FirmwareGate* gate = new (std::nothrow) ota_manager::FirmwareGate(false);  // nobody to ask: exact match only
            if (!gate) fail_and_restart("no memory for the updater");
            Transport t;
            HTTPClient http;
            const String fw_url(cached_info.firmware_url);
            Serial.printf("[OTA Worker] Downloading %s\n", fw_url.c_str());
            http.begin(t.for_url(fw_url), fw_url);
            http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
            http.setRedirectLimit(3);
            http.setTimeout(15000);

            int httpCode = http.GET();
            if (httpCode != HTTP_CODE_OK) {
                Serial.printf("[OTA Worker] HTTP %d, %s\n", httpCode, t.tls_error().c_str());
                fail_and_restart("HTTP error");
            }
            int total_len = http.getSize();
            if (total_len <= 0) fail_and_restart("unknown download size");

            mbedtls_sha256_context sha;
            mbedtls_sha256_init(&sha);
            mbedtls_sha256_starts(&sha, 0);

            WiFiClient* stream = http.getStreamPtr();
            uint8_t buffer[1024];
            int remaining = total_len;
            uint32_t last_data = millis();
            while (remaining > 0) {
                if (!http.connected() && !stream->available()) break;
                size_t avail = stream->available();
                if (avail) {
                    int c = stream->readBytes(buffer, avail > sizeof(buffer) ? sizeof(buffer) : avail);
                    if (c <= 0) continue;
                    mbedtls_sha256_update(&sha, buffer, c);
                    if (!gate->write(buffer, c)) fail_and_restart(gate->why());
                    remaining -= c;
                    last_data = millis();
                } else if (millis() - last_data > 20000) {
                    break;  // stalled download
                }
                vTaskDelay(1);
            }
            http.end();

            uint8_t digest[32];
            mbedtls_sha256_finish(&sha, digest);
            mbedtls_sha256_free(&sha);
            if (remaining != 0) fail_and_restart("download incomplete");
            if (!gate->complete()) fail_and_restart(image_marker::reason(image_marker::Verdict::NoMarker));

            char got[65];
            for (int i = 0; i < 32; i++) sprintf(got + i * 2, "%02x", digest[i]);
            if (strcmp(got, cached_info.sha256) != 0) fail_and_restart("SHA-256 mismatch");
            Serial.println("[OTA Worker] SHA-256 verified.");

            if (!Update.end(true)) fail_and_restart(Update.errorString());
            ota_manager::arm_rollback_guard();
            Serial.println("[OTA Worker] Success. Restarting into the new image.");
            vTaskDelay(500 / portTICK_PERIOD_MS);
            ESP.restart();
        }

        bool is_flashing() { return is_flashing_active; }

        bool execute_firmware_flash() {
            if (strlen(cached_info.firmware_url) == 0 || is_flashing_active) return false;
            is_flashing_active = true;
            if (xTaskCreatePinnedToCore(ota_worker_task, "ota_flash_worker", jobs::job_stack(jobs::OTA_INSTALL), NULL, 5, NULL, 0) != pdPASS) {
                is_flashing_active = false;
                return false;
            }
            return true;
        }
    }
}
#endif  // QRP_HAS(CLOUD_OTA)
