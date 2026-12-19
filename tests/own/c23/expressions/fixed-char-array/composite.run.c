// N3096 6.2.7p3-4, 6.4.5 and 6.7.10p15,23.
// PEER: read-composite.c
#define PREFIX "v2."
extern const char version[];
const char version[] = PREFIX "4";
extern const char version[];
const char empty[] = "";
const char payload[] = "\200\0" "\377";

extern const char tag[3];
const char tag[] = "a\0b";
extern const char tag[];
extern const char padded[5];
const char padded[] = "\x41" "B";
