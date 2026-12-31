// N3096 6.7.5p2. N3220 6.7.6p2.
int alignas(8) measure(void); //! error[ycxx]@+0:5 //! error[gcc] //! error[clang]
