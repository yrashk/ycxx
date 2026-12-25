// N3220 6.2.3p1. An ordinary typedef and a member do not occupy the tag name space.
typedef int Kind;
enum Kind : unsigned char;
struct Packet { Kind Kind; };
