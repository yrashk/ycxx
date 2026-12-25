// N3220 6.7.3.3p5. The underlying type is the unqualified integer type.
enum Status : const unsigned int;
enum Status : unsigned volatile;
enum Status : unsigned int;
