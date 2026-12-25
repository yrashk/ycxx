// N3096 6.2.2p2,4-5 and 6.9.2p1-2. Tentative declarations do not replace an initializer.
// PEER: initialized.cpp
extern int prior;
int prior;
signed int prior = 37;

signed int later = -19;
int later;
extern int later;

int both;
extern signed int both;
int both = 53;
signed both;
extern int both;
