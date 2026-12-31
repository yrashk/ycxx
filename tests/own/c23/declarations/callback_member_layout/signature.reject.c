// N3096 6.2.7 and 6.7.6.3. Equal pointer size cannot make different signatures compatible.
typedef int Parse(int);
typedef int ParseWide(long);
struct Reader { Parse *const parse; };
struct Reader { ParseWide *const parse; }; //! error:8
