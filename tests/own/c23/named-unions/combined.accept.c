// N3220 6.7.3.4p4-5 and 6.7.9p3. The alias and tag denote the same complete type.
typedef union Storage { unsigned char bytes[9]; long word; } Container;
typedef union Storage Container;
