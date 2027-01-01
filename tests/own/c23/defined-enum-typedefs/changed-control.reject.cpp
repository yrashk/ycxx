// [basic.def.odr]. Even one repeated definition is invalid.
typedef enum Code { Failure = -1, Success = 1 } First;
typedef enum Code { Failure = -1, Success = 2 } Second; //! error
