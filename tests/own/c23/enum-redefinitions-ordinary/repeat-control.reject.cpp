// [basic.def.odr]. A second definition is invalid even when the name and value sets match.
enum Signal { Low = -1, High = 1 };
enum Signal { High = 1, Low = -1 }; //! error
