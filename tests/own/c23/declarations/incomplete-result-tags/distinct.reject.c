// N3096 6.2.7 and 6.7.6.3. Distinct incomplete tags already name distinct types.
struct First;
struct Second;
struct First obtain(int);
struct Second obtain(int); //! error:15
