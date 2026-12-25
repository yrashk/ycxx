namespace Published {
template<class T> int lookup(T) { return 1; }
}

namespace Separate {
template int Published::lookup(int); //! error: explicit instantiation outside its enclosing namespace
}
