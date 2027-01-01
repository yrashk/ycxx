// N3096 6.2.1 and 6.5.1.1. The int parameter hides the matching object.
enum Drift : short { Behind = -23 };
enum Drift lag = Behind;
typedef enum Drift Offset;
int hidden(int lag) { return _Generic(lag, Offset: 1); }
//! error@5:39
