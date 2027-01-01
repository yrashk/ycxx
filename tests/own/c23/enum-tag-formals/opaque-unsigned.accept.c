// N3096 6.7.2.3/6 and 6.9.1. A fixed tag is complete before any enumerator list.
enum Key : unsigned int;
enum Key preserve(enum Key);
enum Key preserve(enum Key key) { return key; }
