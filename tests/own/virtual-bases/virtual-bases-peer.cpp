#include "virtual-bases-peer.h"
Base::~Base() {}
template <class T> Is<T>::Is() { this->state = 1; }
template <class T> Os<T>::Os() { this->flags = 2; }
template <class T> IOs<T>::IOs() {}
X::X() {}
IOs<char>& make_ios() { static IOs<char> v; return v; }
Os<char>& make_os() { static Os<char> v; return v; }
X& make_x() { static X v; return v; }
unsigned long peer_size_ios() { return sizeof(IOs<char>); }
unsigned long peer_size_os() { return sizeof(Os<char>); }
unsigned long peer_size_x() { return sizeof(X); }
long peer_offset(X& x) { return offset_of_virtual(x); }
