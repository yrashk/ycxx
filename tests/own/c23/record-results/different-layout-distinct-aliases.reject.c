// These anonymous structure definitions introduce distinct types.
typedef struct { int quotient; int residue; } Narrow;
typedef struct { long quotient; long residue; long status; } Wide;
extern Narrow split(int numerator, int denominator);
extern Wide split(int numerator, int denominator); //! error
