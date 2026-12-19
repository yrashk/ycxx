// N3096 6.2.7, 6.3.1.3, 6.7.10 and 6.9.2. Native targets have 32-bit int.
// PEER: observer.cpp
extern unsigned int masks[5];
unsigned int masks[] = {-1, +2, -3U,};
int offsets[3];
int offsets[3] = {-17, 0, +25};
extern int offsets[];
