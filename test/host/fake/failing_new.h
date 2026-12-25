#pragma once
#include <cstdlib>
#include <new>

// Lets a test run out of memory at any one allocation. Include it in one file only. Kept out of line, or the compiler
// takes malloc and delete for a mistake.
static thread_local int newsLeft = -1;  // the one after this many fails; -1 = none does

__attribute__((noinline)) void* operator new(size_t n) {
  if (newsLeft >= 0 && newsLeft-- == 0) throw std::bad_alloc();
  if (void* p = std::malloc(n ? n : 1)) return p;
  throw std::bad_alloc();
}
__attribute__((noinline)) void operator delete(void* p) noexcept { std::free(p); }
__attribute__((noinline)) void operator delete(void* p, size_t) noexcept { std::free(p); }
