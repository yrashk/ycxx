// [dcl.init.string] requires space for the terminating null character.
// FLAGS: -pedantic-errors
const char tag[3] = "red"; //! error
