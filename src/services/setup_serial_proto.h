#pragma once
// Setup over USB: the line protocol between the web installer page and the board (host-safe;
// test/test_setup_serial). Page -> board, one line each, prefix "QRPSETUP ":
//   HELLO | BEGIN <bytes> | DATA <seq> <text> | APPLY | INFO
//   TEST BL <0-255> | TEST PATTERN <0-3>|OFF | TEST TOUCH ON|OFF | TEST ORIENT <0-3>
//   TEST COLOURS <0-3>|OFF | TEST COLOURFIX <0-3> | TEST LED R|G|B|OFF                 (v0.3.4 board check)
//   TEST TOUCHCAL | TEST TOUCHRESET     (v0.4: calibrate on the CYD, back to the board's values; was the console's)
//   EXPORT | PUT SETTINGS <bytes> | PUT PROFILE <name> <bytes> | PUT LOGO left|right <bytes>, DATA
//   lines, COMMIT                                                                    (v0.3.7 backups over USB)
// The board answers READY, ACK BEGIN, ACK PUT, ACK <seq> or ERR length|seq|timeout|command|name|busy; a COMMIT also
// ERR json|write|failed, or full (v0.4: a new profile while the board keeps its most, profile_cap.h). The JSON
// (at most MAX_JSON bytes, chunks of at most MAX_DATA) is malloc'd at BEGIN and freed by done(),
// an error or the timeout, so the protocol costs no RAM while nobody is setting up.
#include <stddef.h>
#include <stdint.h>

namespace services {
    namespace setup_proto {

        constexpr size_t MAX_JSON = 1024, MAX_DATA = 160;
        constexpr size_t MAX_PUT = 16384;  // a PUT: a splash logo's base64 (~14.4 KB) is the largest
        constexpr size_t MAX_NAME = 24;  // a profile name (config::is_valid_profile_name checks it on COMMIT)
        constexpr uint32_t TIMEOUT_MS = 10000;  // no line for this long mid-transfer: ERR timeout

        enum class Act : uint8_t { None,
                                   Reply,
                                   Apply,
                                   Info,  // INFO: the board answers "BOARD <json>" (what it detected)
                                   Test,  // TEST: the board check (test, value)
                                   Export,  // EXPORT: the board streams its backup
                                   Put };  // COMMIT after PUT: write one part (kind, name, json)
        enum class Kind : uint8_t { None,
                                    Settings,  // {"settings":{...}|null,"secrets":{plain secrets JSON}} (backup_api::apply_plain)
                                    Profile,  // name: the profile
                                    Logo };  // name: "left" or "right"; json: the logo file in base64
        // The board check (v0.3.4): the backlight level, the test pattern in orientation 0-3 (-1 = off), the
        // touch readout on (1) or off (0), saving an orientation 0-3 for this board; the colour squares with colours
        // 0-3 (-1 = off), saving colours 0-3; one LED pin lit (0 red, 1 green, 2 blue, -1 off).
        enum class Test : uint8_t { None,
                                    Backlight,
                                    Pattern,
                                    Touch,
                                    SaveOrient,
                                    Colours,
                                    SaveColours,
                                    Led,
                                    TouchCal };  // 1: start the calibration on the CYD, 0: back to the board's values
        struct Result {
            Act act = Act::None;
            char reply[48] = "";
            const char* json = nullptr;  // Apply: the JSON, NUL-terminated; valid until done()
            size_t json_len = 0;
            Test test = Test::None;
            int value = 0;
            Kind kind = Kind::None;
            char name[MAX_NAME + 1] = "";
        };

        // CRC-32 (IEEE 802.3, as zlib): crc32(0, ...) for the first piece, then the previous result.
        uint32_t crc32(uint32_t crc, const void* data, size_t n);

        class Proto {
        public:
            ~Proto();
            // One complete line, without "\n". busy: a download holds the memory, so a PUT is answered "ERR busy"
            // before its buffer is allocated (the page asks again).
            Result line(const char* l, uint32_t now_ms, bool busy = false);
            Result tick(uint32_t now_ms);  // reports the timeout once
            void done();  // after Apply: frees the JSON

        private:
            char* buf = nullptr;
            size_t want = 0, have = 0;
            uint32_t next_seq = 0, last_ms = 0;
            Kind put_kind = Kind::None;  // None: a settings transfer (BEGIN ... APPLY)
            char put_name[MAX_NAME + 1] = "";
            Result start(size_t n, size_t max);
            void reset();
            Result reply(const char* text);
            Result fail(const char* why);
        };

    }  // namespace setup_proto
}  // namespace services
