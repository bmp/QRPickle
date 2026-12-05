#pragma once
#include <unity.h>
#include "../../src/core/mem_math.h"

inline void test_mem_frag_pct() {
    TEST_ASSERT_EQUAL_UINT8(52, mem::frag_pct(74000, 34804));  // the v0.2.7 baseline
    TEST_ASSERT_EQUAL_UINT8(0, mem::frag_pct(0, 0));  // nothing free: not "100 % fragmented"
    TEST_ASSERT_EQUAL_UINT8(0, mem::frag_pct(1000, 1000));  // one block
    TEST_ASSERT_EQUAL_UINT8(100, mem::frag_pct(1000, 0));
    TEST_ASSERT_EQUAL_UINT8(0, mem::frag_pct(1000, 2000));  // largest > free (sampled apart): clamp
}

inline void test_mem_web_can_serve() {
    TEST_ASSERT_TRUE(mem::web_can_serve(74000, 34804));  // normal
    TEST_ASSERT_TRUE(mem::web_can_serve(12288, 6144));  // exactly at the limits
    TEST_ASSERT_FALSE(mem::web_can_serve(12287, 6144));  // too little free in total
    TEST_ASSERT_FALSE(mem::web_can_serve(60000, 6143));  // no block for a response
    TEST_ASSERT_FALSE(mem::web_can_serve(536, 276));  // the 2026-11-06 crash level
    // While a download holds the network (its TLS session grows after the request was let in), twice the room
    // (v0.3.5 stress run: the heap fell to 2 KB with the web console busy during POTA and update checks).
    TEST_ASSERT_TRUE(mem::web_can_serve(74000, 34804, true));
    TEST_ASSERT_FALSE(mem::web_can_serve(20000, 10000, true));
    TEST_ASSERT_TRUE(mem::web_can_serve(20000, 10000, false));
    TEST_ASSERT_TRUE(mem::web_can_serve(24576, 12288, true));
    // v0.3.6 (stress run 2026-12-04: 0.6 KB free during the update check): a request let in just as a session
    // starts meets it at its peak. With the free heap at the session's start, what is left at the peak counts.
    TEST_ASSERT_FALSE(mem::web_can_serve(66000, 57000, true, 66992));  // 67 KB at the start: ~22 KB at the peak
    TEST_ASSERT_TRUE(mem::web_can_serve(66000, 57000, true, 80000));  // plenty at the start
    TEST_ASSERT_FALSE(mem::web_can_serve(20000, 10000, true, 90000));  // the session has grown: now counts
    // v0.3.7 (stress runs 2026-12-05): GitHub's handshake for the satellite feed took 52-55 KB from the start, so
    // 72 KB at the start leaves ~20 KB at the peak: too little for a request on top.
    TEST_ASSERT_FALSE(mem::web_can_serve(66000, 57000, true, 72000));
    TEST_ASSERT_TRUE(mem::web_can_serve(66000, 57000, true, 78000));
    TEST_ASSERT_TRUE(mem::web_can_serve(66000, 57000, true, 0));  // start unknown: the old rule
    TEST_ASSERT_TRUE(mem::web_can_serve(66000, 57000, false, 30000));  // no session: the start is ignored
}
