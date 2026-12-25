// N3096 6.2.1 and 6.7p3. The parameter already occupies this scope.
void inspect(int n) {
    typedef int n; //! error:17
}
