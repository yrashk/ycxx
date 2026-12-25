// N3096 6.4.5 and 6.7.10. Check the full concatenated length within braces.
// FLAGS: -pedantic-errors
void check(void) {
    char names[2][3] = {{"ab" "cd"}, "ef"}; //! error
}
