// N3096 §§6.2.7p3–4, 6.9.2p2. The C++ peer defines only the extern-only array.
// PEER: owner.cpp
int single[1];
int repeated[4];
int repeated[4];
extern int known[5];
int known[];
int completed[];
extern int completed[3];
int completed[];
extern int supplied[2];
