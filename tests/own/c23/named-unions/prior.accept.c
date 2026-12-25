// N3220 6.7.3.4p4-5,12. The first alias introduces the tag completed by the second declaration.
typedef union Storage Container;
typedef union Storage { unsigned char bytes[9]; long word; } Container;
