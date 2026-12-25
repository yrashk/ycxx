// PEER: observer.cpp
// N3096 6.2.5 and 6.4.5. Native targets have eight-bit bytes.
signed char negative[] = "\xff" "A";
unsigned char positive[] = {"\x80" "F\0!"};
char payload[2] = "\xff\x80";
