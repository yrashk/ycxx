// [temp.explicit]. A class instantiation definition also instantiates its
// already-defined member, even though nothing in this unit calls it.
// PEER: class-caller.cpp
#include "class-template.hpp"

template<class T> T Box<T>::value() const { return T{42}; }
template struct Box<int>;

int call_box();
int main() { return call_box() != 42; }
