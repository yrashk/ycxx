// N3096 6.5.1 and 6.7.8. A typedef name alone is not a value.
int inspect(void) {
    typedef int Item;
    return Item; //! error:12
}
