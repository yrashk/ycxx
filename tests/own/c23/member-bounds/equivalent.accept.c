// N3220 6.6p8 and 6.7.7.3p6. The computed and literal bounds give the same array type.
struct Row { int items[2 + 3 * 4]; };
struct Row { int items[14]; };
