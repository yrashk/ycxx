// N3096 6.7.6.2p1. Check the sign before conversion to size_t.
typedef unsigned char Row[-1]; //! error
