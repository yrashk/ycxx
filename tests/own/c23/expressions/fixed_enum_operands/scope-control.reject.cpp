// [basic.scope.pdecl]. The later enumerator is not yet declared.
enum Stage : unsigned char {
    early = late, //! error:13
    late = 4
};
