// N3096 6.7.10. A row may omit only the final terminator.
// FLAGS: -pedantic-errors
char names[2][2] = {"ab", "cde"}; //! error:27
