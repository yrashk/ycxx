// N3096 6.7p3 and 6.7.6.2p6. The extent is the value after evaluation.
typedef signed int Element;
typedef Element Row[2 + 3];
typedef int Row[5ULL];
typedef Element Row[sizeof(Element) == 4 ? 5U : 1U];
