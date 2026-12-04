#include "web_files.h"
#include "metadata.h"
#include <LittleFS.h>
#include <ctype.h>

namespace web_files {

    static char stamp[16] = "";
    static bool have_files = false;

    void init() {
        have_files = LittleFS.exists("/www/index.html") || LittleFS.exists("/www/index.html.gz");
        File f = LittleFS.open("/www/version.txt", "r");
        if (!f) return;
        const size_t n = f.readBytes(stamp, sizeof(stamp) - 1);
        f.close();
        stamp[n] = '\0';
        for (size_t i = 0; i < n; i++)
            if (!isgraph((unsigned char)stamp[i])) stamp[i] = '\0';  // the line ends at a newline
    }

    const char* version() { return have_files ? stamp : nullptr; }

    State state() { return state_of(version(), meta::FW_VERSION); }

}  // namespace web_files
