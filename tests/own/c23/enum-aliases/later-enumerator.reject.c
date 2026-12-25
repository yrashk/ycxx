// N3220 6.2.1p7 and 6.2.3p1. The subsequent enumerator would redeclare an ordinary name.
typedef enum { Open, Closed } State;
enum { State }; //! error:8
