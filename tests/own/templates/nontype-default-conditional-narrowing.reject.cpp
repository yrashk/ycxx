// [temp.param]/16, [temp.arg.nontype], [dcl.init.list]
// The chosen alternative of a dependent default narrows. Clang reports the default and GCC the use.
template <class T> concept Small = sizeof(T) == 1; template <class T, unsigned char N = Small<T> ? 1 : 300> struct Width {}; Width<char>* fine; Width<int>* bad; //! error
