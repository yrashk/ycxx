// N3096 6.2.7 and 6.7.6.3. The parameters agree but the result tags differ.
enum Line : short { North };
enum Row : short { South };
enum Line select_line(enum Line);
enum Row select_line(enum Line); //! error:10
