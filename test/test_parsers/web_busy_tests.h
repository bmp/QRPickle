#pragma once
// The web server's answer to a refused page (services/web_busy.h): browsers don't retry a refused page, so a page
// gets a small one that reloads itself (2026-12-10: the console stayed blank during the update check after boot).
#include <unity.h>
#include <string.h>
#include "../../src/services/web_busy.h"

static void test_web_busy_pages() {
    TEST_ASSERT_TRUE(web_busy::is_page("/"));
    TEST_ASSERT_TRUE(web_busy::is_page("/index.html"));
    TEST_ASSERT_TRUE(web_busy::is_page("/www/setup.html"));
    TEST_ASSERT_FALSE(web_busy::is_page("/app.js"));  // the console's files reload the page themselves
    TEST_ASSERT_FALSE(web_busy::is_page("/style.css"));
    TEST_ASSERT_FALSE(web_busy::is_page("/api/status"));  // its requests retry (busy_retry.js)
    TEST_ASSERT_FALSE(web_busy::is_page(".html"));
    TEST_ASSERT_FALSE(web_busy::is_page("/html"));
    TEST_ASSERT_FALSE(web_busy::is_page(""));
    TEST_ASSERT_FALSE(web_busy::is_page(nullptr));
    // The page reloads itself without a script and says why.
    TEST_ASSERT_NOT_NULL(strstr(web_busy::PAGE, "http-equiv=\"refresh\""));
    TEST_ASSERT_NOT_NULL(strstr(web_busy::PAGE, "busy"));
    TEST_ASSERT_NULL(strstr(web_busy::PAGE, "<script"));
}
