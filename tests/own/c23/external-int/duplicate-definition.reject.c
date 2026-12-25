// N3096 6.9p5 and 6.9.2p1. Both initializers provide definitions.
// Rejection is a compiler check for this semantic violation, not a required diagnostic.
int quantity = 3;
extern signed int quantity;
signed int quantity = 5; //! error
