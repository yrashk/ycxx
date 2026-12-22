// N3220 6.7.3.3p7 and 6.7.3.4p6. The definition preserves the tag and its underlying type.
enum Band : unsigned char;
enum Band : unsigned char { low = (unsigned char)-2, high };
enum Band : unsigned char;
