// N3096 6.7.5p6–7. N3220 6.7.6p6–7.
alignas(2) int wrong; //! error[ycxx]@+0:1 //! error[gcc] //! error[clang]
