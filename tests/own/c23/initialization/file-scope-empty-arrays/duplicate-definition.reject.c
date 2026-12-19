// WG14 N3096 6.9p5 and 6.9.2p1. Both initialized declarators define the object.
extern int willow_slots[4];
int willow_slots[] = {};
int willow_slots[4] = {}; //! error
