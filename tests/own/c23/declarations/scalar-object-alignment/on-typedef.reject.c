// N3096 6.7.5p2. N3220 6.7.6p2.
typedef alignas(8) int Alias; //! error[ycxx]@+0:9 //! error[gcc] //! error[clang]
