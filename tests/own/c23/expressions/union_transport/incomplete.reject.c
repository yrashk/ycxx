// N3096 6.7.6.3p3. A parameter must be complete at its definition.
union Later;
int probe(union Later value) { return 1; }
union Later { int x; int y; };
//! error[ycxx]@3:17
//! error[gcc]@3:23
//! error[clang]@3:23
