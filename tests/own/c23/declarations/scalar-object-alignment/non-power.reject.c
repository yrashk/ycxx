// N3096 6.2.8p4 and 6.7.5p3,p6. N3220 6.7.6p3,p6.
// Even when the other operand would win, each request must be valid.
alignas(3) alignas(16) int wrong; //! error[ycxx]@+0:9 //! error[gcc] //! error[clang]
