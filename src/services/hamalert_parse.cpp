#include "hamalert_parse.h"
#include "../core/utf8_trim.h"
#include "../core/json_field.h"
#include <stdio.h>
#include <stdlib.h>
#include <strings.h>
#include <ctype.h>
#include <string.h>

namespace services {
    namespace hamalert {

        static const char* skip_space(const char* p) {
            while (*p && isspace((unsigned char)*p)) p++;
            return p;
        }

        // Copies up to cap-1 characters while accept(c) and returns where it stopped (like a scanf
        // field width: a longer field continues into the next one); nullptr if nothing matched.
        template <typename Accept>
        static const char* take(const char* p, char* out, size_t cap, Accept accept) {
            size_t n = 0;
            while (*p && accept(*p) && n < cap - 1) out[n++] = *p++;
            out[n] = '\0';
            return n == 0 ? nullptr : p;
        }

        int split_spot(const char* line, SpotFields& out) {
            memset(&out, 0, sizeof(out));
            if (!line) return 0;
            const char* p = skip_space(line);
            if (strncmp(p, "DX", 2) != 0) return 0;
            p = skip_space(p + 2);
            if (strncmp(p, "de", 2) != 0) return 0;
            p = skip_space(p + 2);

            p = take(p, out.spotter, sizeof(out.spotter), [](char c) { return c != ':'; });
            if (!p || *p != ':') return p ? 1 : 0;
            p = skip_space(p + 1);
            auto not_space = [](char c) { return !isspace((unsigned char)c); };
            p = take(p, out.freq, sizeof(out.freq), not_space);
            if (!p) return 1;
            p = skip_space(p);
            p = take(p, out.call, sizeof(out.call), not_space);
            if (!p) return 2;
            p = skip_space(p);
            p = take(p, out.rest, sizeof(out.rest), [](char c) { return c != '\r' && c != '\n'; });
            utf8_trim_partial(out.rest);  // a long comment may be cut inside a letter
            return p ? 4 : 3;
        }

        bool parse_json_spot(const char* json, JsonSpot& out) {
            memset(&out, 0, sizeof(out));
            if (!json || *json != '{' || !strchr(json, '}')) return false;  // a whole object only
            auto field = [json](const char* key, char* buf, size_t len) { return json_field::get(json, key, buf, len); };
            field("fullCallsign", out.call, sizeof(out.call));
            if (!out.call[0]) field("callsign", out.call, sizeof(out.call));  // missing or empty
            if (!out.call[0]) return false;
            field("frequency", out.freq, sizeof(out.freq));
            field("mode", out.mode, sizeof(out.mode));
            for (char* p = out.mode; *p; p++) *p = (char)toupper((unsigned char)*p);
            field("time", out.time, sizeof(out.time));
            out.time[5] = '\0';  // HH:MM
            char cq[8];
            field("cq", cq, sizeof(cq));
            out.cq = isdigit((unsigned char)cq[0]) ? atoi(cq) : 0;
            if (out.cq < 1 || out.cq > 40) out.cq = 0;

            char source[16], ref[24], name[40], comment[48], entity[40], line[80];
            field("source", source, sizeof(source));
            field("comment", comment, sizeof(comment));
            field("entity", entity, sizeof(entity));
            line[0] = '\0';
            // POTA spots carry the park in wwffRef/wwffName (HamAlert's published samples), so the source
            // decides between POTA and WWFF.
            const bool pota = strcasestr(source, "pota") != nullptr;
            if (field("summitRef", ref, sizeof(ref))) {
                snprintf(out.type, sizeof(out.type), "SOTA");
                snprintf(line, sizeof(line), field("summitName", name, sizeof(name)) ? "%s %s" : "%s", ref, name);
            } else if (field("potaRef", ref, sizeof(ref)) || field("wwffRef", ref, sizeof(ref))) {
                snprintf(out.type, sizeof(out.type), pota ? "POTA" : "WWFF");
                snprintf(line, sizeof(line), field("wwffName", name, sizeof(name)) ? "%s %s" : "%s", ref, name);
            } else if (pota) {
                snprintf(out.type, sizeof(out.type), "POTA");
                snprintf(line, sizeof(line), "%s", comment);
            } else {
                snprintf(out.type, sizeof(out.type), strcasestr(source, "sota") ? "SOTA" : "DXCC");
                snprintf(line, sizeof(line), "%s", entity[0] ? entity : comment);
            }
            utf8_copy(out.info, sizeof(out.info), line);
            return true;
        }

    }  // namespace hamalert
}  // namespace services
