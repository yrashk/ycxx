// N3096 6.2.7 and 6.7.6.3. Matching layouts do not make distinct union tags compatible.
union Front { int x; int y; };
union Back { int x; int y; };
int fetch(union Front);
int fetch(union Back value) { return value.y; } //! error:5
