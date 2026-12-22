// N3220 6.7.3.4p1. A union cannot reuse an enumeration tag.
enum Status : int;
union Status; //! error
