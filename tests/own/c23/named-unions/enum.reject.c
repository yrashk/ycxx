// N3220 6.7.3.4p1. The enum and union share the tag name space.
union Status;
enum Status : int; //! error
