template<class T> T expects_nothrow(T) noexcept;
template<> int expects_nothrow(int) noexcept(false);

template<class T> T expects_throw(T) noexcept(false);
template<> int expects_throw(int) noexcept;

template<class T> T depends(T) noexcept(sizeof(T) == sizeof(int));
template<> int depends(int);
