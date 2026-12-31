// N3096 6.7.10. Neither unnamed bit-field takes a positional initializer.
struct Marker { int first; unsigned : 3; unsigned : 0; int last; };
struct Marker sample = {11, 29};
