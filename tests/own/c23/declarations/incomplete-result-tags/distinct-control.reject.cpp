// [over.load] and [dcl.link]. The result alone cannot distinguish these declarations.
struct First;
struct Second;
extern "C" First obtain(int);
extern "C" Second obtain(int); //! error
