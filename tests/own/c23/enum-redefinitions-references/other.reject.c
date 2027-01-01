// N3096 6.2.3 and 6.7.2.3p8. The other tag cannot reuse C even with the same value.
enum R { C = 7 };
enum Other { C = C };
//! error@3:14
