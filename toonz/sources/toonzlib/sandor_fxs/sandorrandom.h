#pragma once

#ifndef SANDORRANDOM_H
#define SANDORRANDOM_H

// The random numbers of the sandor fxs (known issue 18a): rand() and srand()
// of the C library gave other sequences on other platforms (glibc and the
// macOS libc differ), and one sequence for all the threads, so that renders
// on several threads drew in the order the threads came. Here: the generator
// the C standard gives as an example (the same numbers everywhere), one for
// each thread, seeded by the fx's computation as it starts.
namespace sandor {

const int RandMax = 32767;

inline unsigned long &randomState() {
  thread_local unsigned long next = 1;
  return next;
}

// as srand()
inline void srand(unsigned int seed) { randomState() = seed; }

// as rand(): [0, RandMax]
inline int rand() {
  unsigned long &next = randomState();
  next                = (next * 1103515245UL + 12345UL) & 0xffffffffUL;
  return (int)((next / 65536UL) % 32768UL);
}

}  // namespace sandor

#endif
