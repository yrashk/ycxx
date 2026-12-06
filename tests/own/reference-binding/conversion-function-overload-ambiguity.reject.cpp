// Under [over.ics.rank]/3.3, sequences using different conversion functions or different
// specializations of a conversion function template are indistinguishable (#2714).
struct Both { operator int&(); operator int&&(); };
void regular(int&);
void regular(int&&);
void qualified(const int&);
void qualified(int&&);
void check_regular() { regular(Both{}); } //! error
void check_qualified() { qualified(Both{}); } //! error

struct Converts { template<class T> operator T&(); };
void deduced(int&);
void deduced(const int&);
void check_template() { deduced(Converts{}); } //! error
