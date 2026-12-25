// N3220 6.7.3.4p1 and 6.7.7.4p14. Different parameter types change the callback type.
typedef int (*Filter)(int);
typedef int (*WideFilter)(long);
struct Rule { Filter apply; };
struct Rule { WideFilter apply; }; //! error:8
