// N3096 6.2.3 and 6.7p3. Objects and typedefs share the ordinary name space.
void inspect(void) {
    int n = 1;
    typedef short n; //! error:19
}
