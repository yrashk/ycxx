// N3220 6.7.3.4p1. A structure tag cannot subsequently denote an enumeration.
struct Status;
enum Status : int; //! error
