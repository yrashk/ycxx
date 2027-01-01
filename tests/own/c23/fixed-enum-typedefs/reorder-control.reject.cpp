// [basic.def.odr]. Matching enumerator values do not permit a second definition.
typedef enum Code : short { Stop = 0, Go = 2 } First;
typedef enum Code : signed short { Go = 2, Stop = 0 } Second; //! error
