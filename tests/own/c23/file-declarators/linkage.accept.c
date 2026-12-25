// N3096 6.2.2p4. Only the previously declared name inherits internal linkage.
static int local;
extern int visible, local, more;
static int local = 4;
int visible = 1, more = 2;
