// N3096 6.7p3. A second alias must denote the same type.
void inspect(void) {
    typedef int Word;
    typedef unsigned int Word; //! error:26
}
