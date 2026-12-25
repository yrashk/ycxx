// N3096 §§6.2.2p4–5, 6.9.2p2,p5. The peer supplies only the extern-only object.
// PEER: owner.cpp
int single[];
int repeated[];
extern int repeated[];
int repeated[];
extern int supplied[];
extern int supplied[];
