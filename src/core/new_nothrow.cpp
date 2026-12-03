// The nothrow forms of operator new, replaced (allowed by the C++ standard) because the firmware is built
// without C++ exceptions (platformio.ini, CONFIG_COMPILER_CXX_EXCEPTIONS=n): libstdc++'s own versions call the
// throwing operator new and catch std::bad_alloc, and with no unwind tables that catch never happens, so a
// failed `new (std::nothrow)` aborted the board instead of returning nullptr (review 2026-12-03; seen in the
// disassembly). AsyncTCP, the web server and the satellite code test for nullptr when memory is short.
// libstdc++'s operator delete calls free(), which matches malloc() here.
#include <new>
#include <stdlib.h>

void* operator new(std::size_t size, const std::nothrow_t&) noexcept { return malloc(size ? size : 1); }

void* operator new[](std::size_t size, const std::nothrow_t&) noexcept { return malloc(size ? size : 1); }
