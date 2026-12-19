// N3096 6.2.3 and 6.7p3. A same-scope object cannot hide the alias.
void inspect(void) {
    typedef int Item;
    int Item = 1; //! error:9
}
