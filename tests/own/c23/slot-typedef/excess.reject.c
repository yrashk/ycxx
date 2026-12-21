// N3096 6.7.10. The alias supplies the bound of the initialized object.
typedef int *Pair[2];
Pair items = {nullptr, nullptr, nullptr}; //! error
