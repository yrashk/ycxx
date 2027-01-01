// N3096 6.2.3 and 6.7. The ordinary name is already an object.
int Used;
enum R { Used = 7 };
//! error@3:10
