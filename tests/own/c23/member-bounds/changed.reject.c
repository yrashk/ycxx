// N3220 6.7.3.4p1 and 6.7.7.3p6. The array members have different constant bounds.
struct Row { int items[2 + 3 * 4]; };
struct Row { int items[20]; }; //! error:8
