#pragma once
// Setup over USB: the line protocol between the web installer page and the board (host-safe;
// test/test_setup_serial). Page -> board, one line each, prefix "QRPSETUP ":
//   HELLO | BEGIN <bytes> | DATA <seq> <text> | APPLY | INFO
//   TEST BL <0-255> | TEST PATTERN <0-3>|OFF | TEST TOUCH ON|OFF | TEST ORIENT <0-3>
//   TEST COLOURS <0-3>|OFF | TEST COLOURFIX <0-3> | TEST LED R|G|B|OFF                 (v0.3.4 board check)
// The board answers READY, ACK BEGIN, ACK <seq> or ERR length|seq|timeout|command. The JSON
// (at most MAX_JSON bytes, chunks of at most MAX_DATA) is malloc'd at BEGIN and freed by done(),
// an error or the timeout, so the protocol costs no RAM while nobody is setting up.
#include <stddef.h>
#include <stdint.h>

namespace services {
    namespace setup_proto {

        constexpr size_t MAX_JSON = 1024, MAX_DATA = 160;
        constexpr uint32_t TIMEOUT_MS = 10000;  // no line for this long mid-transfer: ERR timeout

        enum class Act : uint8_t { None,
                                   Reply,
                                   Apply,
                                   Info,  // INFO: the board answers "BOARD <json>" (what it detected)
                                   Test };  // TEST: the board check (test, value)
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
                                    Led };
        struct Result {
            Act act = Act::None;
            char reply[48] = "";
            const char* json = nullptr;  // Apply: the JSON, NUL-terminated; valid until done()
            size_t json_len = 0;
            Test test = Test::None;
            int value = 0;
        };

        class Proto {
        public:
            ~Proto();
            Result line(const char* l, uint32_t now_ms);  // one complete line, without "\n"
            Result tick(uint32_t now_ms);  // reports the timeout once
            void done();  // after Apply: frees the JSON

        private:
            char* buf = nullptr;
            size_t want = 0, have = 0;
            uint32_t next_seq = 0, last_ms = 0;
            void reset();
            Result reply(const char* text);
            Result fail(const char* why);
        };

    }  // namespace setup_proto
}  // namespace services
