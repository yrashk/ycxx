template<class T> T expects_nothrow(T) noexcept;
template<> int expects_nothrow(int) noexcept(false); //! error

template<class T> T expects_throw(T) noexcept(false);
template<> int expects_throw(int) noexcept; //! error

template<class T> T depends(T) noexcept(sizeof(T) == sizeof(int));
template<> int depends(int); //! error
