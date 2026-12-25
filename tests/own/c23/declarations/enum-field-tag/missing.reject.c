// N3220 6.7.3.2 and 6.7.3.4. The member requires a complete type.
struct Queue {
    enum Missing state;
};
//! error[ycxx]@3:10
//! error[gcc]@3:10
//! error[gcc]@3:18
//! error[clang]@3:10
//! error[clang]@3:18
