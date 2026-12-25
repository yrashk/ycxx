// N3096 §§6.2.7p3–4, 6.9.2p2. Check the source type independently of storage.
int slots[];
extern int slots[3];
static_assert(sizeof slots == 3 * sizeof(int));
