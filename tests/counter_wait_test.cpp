#include "../pc/src/counter_wait.h"

#include <cassert>

int main() {
  nfs::CounterWait wait;
  // A moving counter, including a wrap, must never block.
  for (unsigned i = 0; i < 512; ++i) assert(!wait.DelayMicros(0xffffff00u + i));
  assert(!wait.DelayMicros(42));
  for (unsigned i = 1; i < 32; ++i) assert(!wait.DelayMicros(42));
  for (unsigned i = 32; i < 40; ++i) assert(wait.DelayMicros(42) == 60);
  for (unsigned i = 0; i < 1000; ++i) assert(wait.DelayMicros(42) == 160);
  nfs::CounterWait other;
  assert(!other.DelayMicros(42));
  assert(!wait.DelayMicros(43));
  assert(!wait.DelayMicros(42));
  // Match the original game's zero-initialized wait history.
  nfs::CounterWait zero;
  for (unsigned i = 1; i < 32; ++i) assert(!zero.DelayMicros(0));
  assert(zero.DelayMicros(0) == 60);
}
