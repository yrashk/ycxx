// N3096 6.2.7 and 6.7.6.3. Equal array bounds do not make distinct tags compatible.
struct Pair { int lane[2]; };
struct Other { int lane[2]; };
int read_pair(struct Pair);
int read_pair(struct Other value) { return value.lane[0]; } //! error:5
