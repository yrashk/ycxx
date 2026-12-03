// [dcl.align]/5: a specialization's class-head alignment weaker than its natural alignment (#303).
// XFAIL: gcc GCC 16.2 accepts a request below the natural alignment.
template <class T> struct alignas(T) Holder { long long value; }; //! error
Holder<char> holder;
