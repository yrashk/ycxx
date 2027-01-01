// N3096 6.2.7, 6.7.2.2 and 6.7.6.3. A prototype retains the narrow formal.
enum Step : short { Reverse = -1 };
int advance(enum Step);
int advance(int); //! error:5
