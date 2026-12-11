// [temp.friend]/9 (#1765): a friend function template declaration whose constraints name a
// template parameter of the enclosing class template must be a definition. One whose
// constraints name only its own parameters is a declaration of the namespace's template.
template <class T, class U>
concept Same = __is_same(T, U);

template <class T>
class M {
    template <Same<T> U>
    friend int a(const M<U>&); //! error
    template <class U>
        requires Same<U, T>
    friend int b(const M<U>&); //! error
    template <class U>
    friend int c(const M<U>&) //! error
        requires(sizeof(U) > sizeof(T));
    template <Same<int> U>
    friend int d(const M<U>&);
};

M<int> m;
