// N3096 6.2.7 and 6.7p4. Both declarations must qualify the object consistently.
struct Meter { int count; };
struct Meter total = {3};
extern const struct Meter total; //! error:27
