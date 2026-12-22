// N3220 6.2.3p1 and 6.7.1p4. The earlier typedef name is an ordinary identifier.
typedef int Mode;
enum { Mode }; //! error:8
