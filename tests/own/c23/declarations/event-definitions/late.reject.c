// N3220 6.7.7.4. The typedef still names an incomplete type at the definition.
typedef struct Event Entry;
int submit(Entry item) { return 0; }
struct Event { int time; int change; };
//! error[ycxx]@3:12
//! error[gcc]@3:18
//! error[clang]@3:18
