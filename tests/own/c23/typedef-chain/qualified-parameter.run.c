// N3220 6.7.7.4 and 6.7.9, C++ [dcl.typedef] and [dcl.fct].
// PEER: observer.cpp
typedef int Sample;
typedef const Sample Fixed;
typedef Fixed Reading;

Sample adjust(int value);
Sample adjust(Reading value) {
    return value + 7;
}
