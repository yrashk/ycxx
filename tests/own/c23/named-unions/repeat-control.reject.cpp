// [basic.def.odr]. Even matching union definitions cannot repeat in one translation unit.
union Sample { unsigned int value; char label[4]; };
typedef union Sample { unsigned value; char label[4]; } Reading; //! error:15
