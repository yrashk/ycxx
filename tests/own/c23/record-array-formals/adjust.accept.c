// N3220 6.7.7.3 and 6.7.7.4. Only the outer array bound disappears.
struct Stamp { long whole; long fraction; };
int schedule(const struct Stamp times[2]);
int schedule(const struct Stamp *);
int schedule(const struct Stamp [1 + 3]);
int schedule(const struct Stamp times[]);
void reset(struct Stamp *);
void reset(struct Stamp slots[3]);
void reset(struct Stamp []);
