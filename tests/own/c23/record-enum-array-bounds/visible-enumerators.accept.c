typedef unsigned char Octet;
enum { Dictionary = 32768, Match = 258 };
struct Buffer { Octet prefix; Octet data[Dictionary + Match - 1]; unsigned short stamp; };
