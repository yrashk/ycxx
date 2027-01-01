// N3096 6.5.3.4p1 and 6.7.5p4. N3220 6.5.4.4p1 and 6.7.6p4.
alignas(void) int wrong; //! error[ycxx]@+0:9 //! error[gcc] //! error[clang]
