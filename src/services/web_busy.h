#pragma once
// The web server's answer while a download needs the memory (its memory gate, mem::web_can_serve): a 503, which
// the web console's own requests retry (busy_retry.js) and its files answer by reloading the page (index.html).
// Browsers don't retry a refused page, so a page gets a small one that reloads itself (the console stayed blank
// during the update check after boot, 2026-12-10). Host-safe (test/test_parsers).
#include <string.h>

namespace web_busy {

    // Whether a GET for this path is a page: the console's "/" or an .html file.
    inline bool is_page(const char* path) {
        if (!path) return false;
        if (!strcmp(path, "/")) return true;
        const size_t n = strlen(path);
        return n > 6 && !strcmp(path + n - 5, ".html") && path[n - 6] != '/';
    }

    // Small on purpose: sent as a plain reply (a ~200 B copy on the heap). A refresh needs no script.
    static constexpr char PAGE[] =
        "<!DOCTYPE html><meta charset=\"utf-8\"><meta http-equiv=\"refresh\" content=\"3\"><title>QRPickle</title>"
        "<p>The CYD is busy with a download. This page reloads in a moment.</p>";

}  // namespace web_busy
