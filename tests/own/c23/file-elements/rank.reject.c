// N3096 6.2.5 and 6.2.7. Equal width does not make the element ranks interchangeable.
typedef long Count;
Count counts[2] = {1, 2};
extern long long counts[2]; //! error:18
