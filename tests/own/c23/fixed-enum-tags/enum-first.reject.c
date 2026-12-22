// N3220 6.7.3.4p1. The enumeration and structure tags share one name space.
enum Status : int;
struct Status; //! error
