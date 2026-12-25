// N3096 6.7.2.2 and 6.7.2.3. A second definition changes the enumerator list.
enum Color { Red };
enum Color { Green };
//! error[ycxx]@3:6
//! error[gcc]@3:14
//! error[clang]@3:6
