// N3220 6.7.3.3p5. Another enumeration cannot supply the fixed underlying type.
enum Code : int;
enum State : enum Code; //! error
