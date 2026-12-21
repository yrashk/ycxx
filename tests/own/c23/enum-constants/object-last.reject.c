// N3220 6.2.3p1 and 6.7.1p4. The enumerator occupies the name before the object declaration.
enum { Mode };
int Mode; //! error:5
