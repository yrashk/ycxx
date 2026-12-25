// [dcl.enum] and [expr.cast]. The explicit conversion leaves room for one successor.
enum Band : unsigned char;
enum Band : unsigned char { low = (unsigned char)-2, high };
enum Band : unsigned char;
