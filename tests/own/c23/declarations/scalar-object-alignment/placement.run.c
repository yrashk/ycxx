// N3096 6.7.5p2–8 and 6.9.2p2. N3220 6.7.6p2–8 and 6.9.3p2.
// REQUIRES: linux-x86_64
// PARITY: #3424 covers hosted mixed-object runs elsewhere. The daemon test checks all three native object formats.
// PEER: placement-observer.c
// EXIT: 0
enum { Measure = 4 };

extern int report;
int alignas(double) report = 8351;
extern int report;

alignas(Measure * 4) extern int count;
alignas(16) int count;

alignas(1) alignas(32) int signal_strength = 6143;
_Alignas(8) char marker;
alignas(0) int neutral = 27;
alignas(32) extern int absent;

int ordinary = 19;
