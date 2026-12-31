// N3096 6.6 and 6.7.5p1. N3220 6.7.6p1.
alignas(8.0) int wrong; //! error[ycxx]@+0:9 //! error[gcc] //! error[clang]
