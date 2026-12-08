// [basic.stc.dynamic.deallocation]/3: the placement parameters can depend on the
// template. The first parameter and return type cannot, and one parameter is insufficient.
template<class T> void operator delete(T*, int); //! error
template<class T> T operator delete[](void*, int); //! error
template<int> void operator delete(void*); //! error
