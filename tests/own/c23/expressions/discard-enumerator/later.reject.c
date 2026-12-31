// N3096 6.2.1 and 6.7.2.2. The declaration follows the use.
void bad(int n) {
    (void)(n < Bound); //! error:16
}
enum { Bound = 7 };
