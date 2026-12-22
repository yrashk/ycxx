// N3220 6.7.3.3p5. A bit-precise integer type cannot be the fixed underlying type.
enum Mode : unsigned _BitInt(8); //! error
