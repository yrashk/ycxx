// N3096 6.7.2.2. The same enumerator value cannot reconcile distinct fixed bases.
enum Code : int { Ready = 7 };
enum Code : unsigned int { Ready = 7 };
//! error@3:6
