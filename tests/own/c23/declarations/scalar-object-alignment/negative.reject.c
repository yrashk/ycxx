// N3096 6.2.8p4 and 6.7.5p3,p6. N3220 6.7.6p3,p6.
alignas(-8) int wrong; //! error[ycxx]@+0:9 //! error[gcc] //! error[clang]
