template<class> struct Holder {};
template<class... Args>
struct Unexpanded : Holder<void(Args)> {};  //! error: Args has no pack expansion
