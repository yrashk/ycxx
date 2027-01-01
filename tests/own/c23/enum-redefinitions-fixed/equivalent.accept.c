// N3096 6.7.2.2 and 6.7.2.3. The order of the base type specifiers is immaterial.
enum Count : unsigned short { First = 1, Second };
enum Count : short unsigned int { First = 1, Second = 2 };
