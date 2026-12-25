// N3220 §6.9.3p1–2. Both tentative declarations refer to the initialized object.
typedef unsigned short Word;
static const Word table[3];
static const unsigned short table[3] = {7, 11};
static const Word table[3];
