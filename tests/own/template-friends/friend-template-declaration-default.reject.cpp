// [temp.param]/12: a friend function template declaration that is not a definition gives no
// default template argument.
class L {
    template <class F = int> friend F use(const L&); //! error
};
