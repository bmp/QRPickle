#pragma once
// The web console's files against the firmware (v0.3.5, owner 2026-12-03): the filesystem build stamps the
// files with FW_VERSION (www/version.txt); an update by Cloud OTA changes only the firmware.
#include <unity.h>
#include <string.h>
#include "../../src/core/web_files_rule.h"

static void test_web_files_state_and_text() {
    using namespace web_files;
    char t[96];
    TEST_ASSERT_EQUAL_INT(State::Match, state_of("v0.3.5", "v0.3.5"));
    TEST_ASSERT_FALSE(warning(State::Match, "v0.3.5", "v0.3.5", t, sizeof(t)));
    TEST_ASSERT_EQUAL_INT(State::Older, state_of("v0.3.4", "v0.3.5"));
    TEST_ASSERT_TRUE(warning(State::Older, "v0.3.4", "v0.3.5", t, sizeof(t)));
    TEST_ASSERT_EQUAL_STRING("Web files v0.3.4, firmware v0.3.5: update littlefs.bin (web console, System Info)", t);
    TEST_ASSERT_EQUAL_INT(State::Unstamped, state_of("", "v0.3.5"));  // files from before v0.3.5
    TEST_ASSERT_TRUE(warning(State::Unstamped, "", "v0.3.5", t, sizeof(t)));
    TEST_ASSERT_EQUAL_STRING("Web files from before v0.3.5: update littlefs.bin (web console, System Info)", t);
    TEST_ASSERT_EQUAL_INT(State::Newer, state_of("v0.3.6", "v0.3.5"));
    TEST_ASSERT_TRUE(warning(State::Newer, "v0.3.6", "v0.3.5", t, sizeof(t)));
    TEST_ASSERT_EQUAL_STRING("Web files v0.3.6 are newer than the firmware v0.3.5: update the firmware", t);
    TEST_ASSERT_EQUAL_INT(State::NoFiles, state_of(nullptr, "v0.3.5"));  // no filesystem at all
    TEST_ASSERT_TRUE(warning(State::NoFiles, nullptr, "v0.3.5", t, sizeof(t)));
    TEST_ASSERT_EQUAL_STRING("No web console files: write littlefs.bin", t);
    char small[8];
    warning(State::Older, "v0.3.4", "v0.3.5", small, sizeof(small));  // cut, terminated
    TEST_ASSERT_EQUAL_size_t(7, strlen(small));
}

// v0.4 (review 2026-12-10): the status dot asks for an upload only when one helps: older, unstamped or missing
// files. Newer files (a rollback after a filesystem upload) only show on the Cloud OTA screen.
static void test_web_files_needs_upload() {
    using namespace web_files;
    TEST_ASSERT_FALSE(needs_upload(State::Match));
    TEST_ASSERT_TRUE(needs_upload(State::Older));
    TEST_ASSERT_TRUE(needs_upload(State::Unstamped));
    TEST_ASSERT_TRUE(needs_upload(State::NoFiles));
    TEST_ASSERT_FALSE(needs_upload(State::Newer));
}
