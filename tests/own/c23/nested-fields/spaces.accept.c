// N3220 6.2.3p1. The typedef, tag and member names occupy separate name spaces.
typedef int Stamp;
struct Stamp { long seconds; };
struct Event {
    struct Stamp Stamp;
    struct Stamp expiry;
};
