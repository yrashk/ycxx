// [dcl.enum]. Changing the underlying type is ill-formed.
enum Level : unsigned short;
enum Level : signed short; //! error
