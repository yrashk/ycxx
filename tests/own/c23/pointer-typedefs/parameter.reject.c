// N3096 6.2.3 and 6.7p3. A pointer alias cannot redeclare the parameter.
void check(int count) {
    typedef int Number, *count; //! error:26
}
