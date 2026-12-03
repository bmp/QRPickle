#pragma once
// Keep the first `max` items of an order while the items arrive one by one, in a caller's array of `max`
// entries (insertion; the lists are small). One place for it: the APRS list order and the nearest APRS
// weather reports (review 2026-12-03: both wrote or read past what they kept). Host-safe (test/test_units).
#include <stddef.h>

namespace top_n {

    // out[0..count) is in order; before(a, b): a goes before b (ties keep the arrival order). Returns the new
    // count (at most max); an item that would land after the last place is dropped.
    template <typename T, typename Before>
    size_t insert(T* out, size_t count, size_t max, const T& item, Before before) {
        size_t j = count;
        while (j > 0 && before(item, out[j - 1])) j--;
        if (j >= max) return count;
        if (count < max) count++;  // else the last item drops out
        for (size_t k = count - 1; k > j; k--) out[k] = out[k - 1];
        out[j] = item;
        return count;
    }

}  // namespace top_n
