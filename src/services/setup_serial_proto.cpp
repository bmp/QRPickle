#include "setup_serial_proto.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace services {
    namespace setup_proto {

        namespace {
            constexpr char PREFIX[] = "QRPSETUP ";
            constexpr size_t PREFIX_LEN = sizeof(PREFIX) - 1;

            // "<digits>" followed by end or a space; false otherwise.
            bool number(const char*& p, unsigned long& out) {
                if (*p < '0' || *p > '9') return false;
                char* end = nullptr;
                out = strtoul(p, &end, 10);
                if (*end != '\0' && *end != ' ') return false;
                p = end;
                return true;
            }
        }  // namespace

        uint32_t crc32(uint32_t crc, const void* data, size_t n) {
            const uint8_t* p = static_cast<const uint8_t*>(data);
            crc = ~crc;
            while (n--) {
                crc ^= *p++;
                for (int k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
            }
            return ~crc;
        }

        Proto::~Proto() { free(buf); }

        void Proto::reset() {
            if (buf) {  // the transfer can hold passwords and keys: cleared before the memory goes back
                volatile char* v = buf;
                for (size_t i = 0; i <= want; i++) v[i] = 0;
            }
            free(buf);
            buf = nullptr;
            want = have = 0;
            next_seq = 0;
            put_kind = Kind::None;
            put_name[0] = '\0';
        }

        // Allocates the transfer of n bytes (BEGIN or PUT); the caller sets put_kind and put_name after.
        Result Proto::start(size_t n, size_t max) {
            if (n == 0 || n > max) return fail("length");
            reset();
            buf = static_cast<char*>(malloc(n + 1));
            if (!buf) return fail("length");
            want = n;
            return Result{};
        }

        void Proto::done() { reset(); }

        Result Proto::reply(const char* text) {
            Result r;
            r.act = Act::Reply;
            snprintf(r.reply, sizeof(r.reply), "%s%s", PREFIX, text);
            return r;
        }

        Result Proto::fail(const char* why) {
            reset();
            char t[24];
            snprintf(t, sizeof(t), "ERR %s", why);
            return reply(t);
        }

        Result Proto::tick(uint32_t now_ms) {
            if (buf && now_ms - last_ms > TIMEOUT_MS) return fail("timeout");
            return Result{};
        }

        Result Proto::line(const char* l, uint32_t now_ms, bool busy) {
            if (!l || strncmp(l, PREFIX, PREFIX_LEN) != 0) return Result{};
            const char* cmd = l + PREFIX_LEN;
            last_ms = now_ms;

            if (strcmp(cmd, "HELLO") == 0) return reply("READY");

            if (strncmp(cmd, "BEGIN ", 6) == 0) {
                const char* p = cmd + 6;
                unsigned long n = 0;
                if (!number(p, n) || *p) return fail("length");
                const Result r = start(n, MAX_JSON);
                return r.act == Act::None ? reply("ACK BEGIN") : r;
            }

            if (strcmp(cmd, "EXPORT") == 0) {
                if (buf) return fail("seq");  // mid-transfer
                Result r;
                r.act = Act::Export;
                return r;
            }

            if (strncmp(cmd, "PUT ", 4) == 0) {
                if (busy) return reply("ERR busy");  // nothing allocated, nothing started
                const char* p = cmd + 4;
                Kind kind = Kind::None;
                bool named = false;
                static const struct {
                    const char* word;
                    Kind kind;
                    bool named;
                } KINDS[] = {{"SETTINGS ", Kind::Settings, false},
                             {"PROFILE ", Kind::Profile, true},
                             {"LOGO ", Kind::Logo, true}};
                for (const auto& k : KINDS) {
                    if (strncmp(p, k.word, strlen(k.word)) == 0) {
                        kind = k.kind;
                        named = k.named;
                        p += strlen(k.word);
                        break;
                    }
                }
                if (kind == Kind::None) return reply("ERR command");
                char name[MAX_NAME + 1] = "";
                if (named) {
                    // "<name> <bytes>": the name is the token before the last space
                    const char* sp = strrchr(p, ' ');
                    const size_t len = sp ? (size_t)(sp - p) : 0;
                    if (len == 0 || len > MAX_NAME || memchr(p, ' ', len)) return reply("ERR name");
                    memcpy(name, p, len);
                    name[len] = '\0';
                    if (kind == Kind::Logo && strcmp(name, "left") != 0 && strcmp(name, "right") != 0) return reply("ERR name");
                    p = sp + 1;
                }
                unsigned long n = 0;
                if (!number(p, n) || *p) return reply("ERR command");
                const Result r = start(n, MAX_PUT);
                if (r.act != Act::None) return r;
                put_kind = kind;
                memcpy(put_name, name, sizeof(put_name));
                return reply("ACK PUT");
            }

            if (strncmp(cmd, "DATA ", 5) == 0) {
                const char* p = cmd + 5;
                unsigned long seq = 0;
                if (!buf || !number(p, seq) || seq != next_seq || (*p && *p != ' ')) return fail("seq");
                const char* text = *p ? p + 1 : p;  // everything after "<seq> ", spaces included
                const size_t n = strlen(text);
                if (n > MAX_DATA || have + n > want) return fail("length");
                memcpy(buf + have, text, n);
                have += n;
                char t[16];
                snprintf(t, sizeof(t), "ACK %lu", seq);
                next_seq++;
                return reply(t);
            }

            if (strcmp(cmd, "INFO") == 0) {
                if (buf) return fail("seq");  // mid-transfer: finish or time out first
                Result r;
                r.act = Act::Info;
                return r;
            }

            if (strncmp(cmd, "TEST ", 5) == 0) {
                if (buf) return fail("seq");  // mid-transfer
                const char* p = cmd + 5;
                Result r;
                r.act = Act::Test;
                unsigned long n = 0;
                if (strncmp(p, "BL ", 3) == 0) {
                    p += 3;
                    if (!number(p, n) || *p || n > 255) return reply("ERR command");
                    r.test = Test::Backlight;
                } else if (strcmp(p, "PATTERN OFF") == 0) {
                    r.test = Test::Pattern;
                    r.value = -1;
                    return r;
                } else if (strncmp(p, "PATTERN ", 8) == 0) {
                    p += 8;
                    if (!number(p, n) || *p || n > 3) return reply("ERR command");
                    r.test = Test::Pattern;
                } else if (strcmp(p, "TOUCH ON") == 0 || strcmp(p, "TOUCH OFF") == 0) {
                    r.test = Test::Touch;
                    n = p[7] == 'N' ? 1 : 0;
                } else if (strcmp(p, "TOUCHCAL") == 0 || strcmp(p, "TOUCHRESET") == 0) {
                    r.test = Test::TouchCal;
                    n = p[5] == 'C' ? 1 : 0;
                } else if (strncmp(p, "ORIENT ", 7) == 0) {
                    p += 7;
                    if (!number(p, n) || *p || n > 3) return reply("ERR command");
                    r.test = Test::SaveOrient;
                } else if (strcmp(p, "COLOURS OFF") == 0) {
                    r.test = Test::Colours;
                    r.value = -1;
                    return r;
                } else if (strncmp(p, "COLOURS ", 8) == 0) {
                    p += 8;
                    if (!number(p, n) || *p || n > 3) return reply("ERR command");
                    r.test = Test::Colours;
                } else if (strncmp(p, "COLOURFIX ", 10) == 0) {
                    p += 10;
                    if (!number(p, n) || *p || n > 3) return reply("ERR command");
                    r.test = Test::SaveColours;
                } else if (strncmp(p, "LED ", 4) == 0) {
                    const char* c = p + 4;
                    if (strcmp(c, "OFF") == 0) {
                        r.test = Test::Led;
                        r.value = -1;
                        return r;
                    }
                    const char* rgb = "RGB";
                    const char* at = (c[0] && !c[1]) ? strchr(rgb, c[0]) : nullptr;
                    if (!at) return reply("ERR command");
                    r.test = Test::Led;
                    n = (unsigned long)(at - rgb);
                } else {
                    return reply("ERR command");
                }
                r.value = (int)n;
                return r;
            }

            if (strcmp(cmd, "COMMIT") == 0) {
                if (!buf || put_kind == Kind::None) return fail("seq");
                if (have != want) return fail("length");
                buf[have] = '\0';
                Result r;
                r.act = Act::Put;
                r.kind = put_kind;
                memcpy(r.name, put_name, sizeof(r.name));
                r.json = buf;
                r.json_len = have;
                return r;
            }

            if (strcmp(cmd, "APPLY") == 0) {
                if (!buf || put_kind != Kind::None) return fail("seq");
                if (have != want) return fail("length");
                buf[have] = '\0';
                Result r;
                r.act = Act::Apply;
                r.json = buf;
                r.json_len = have;
                return r;
            }

            return reply("ERR command");
        }

    }  // namespace setup_proto
}  // namespace services
