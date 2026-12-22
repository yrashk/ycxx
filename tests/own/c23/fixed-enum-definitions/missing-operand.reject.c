// N3096 6.5.4p1. The type name in a cast must be followed by an operand.
enum Band : unsigned char { low = (unsigned char) }; //! error:51
