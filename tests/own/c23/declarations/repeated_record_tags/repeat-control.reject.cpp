// [basic.def.odr]. A second class definition is ill-formed even with the same type.
struct Brief { int code; };
typedef struct Brief Summary;
struct Envelope { struct Brief data; };
struct Envelope { Summary data; }; //! error:8
