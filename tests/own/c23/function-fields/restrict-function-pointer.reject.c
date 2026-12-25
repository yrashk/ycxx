typedef int GroveCallback(int);
struct Grove {
    GroveCallback *restrict call;
};
// N3096 6.7.3. A function is not an object type.
//! error[ycxx]@3:20
//! error[gcc]@3:5
//! error[clang]@3:19
