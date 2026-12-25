// N3096 6.7.3. Const applies to the elements, changing the declared type.
typedef int Row[2];
Row values = {1};
extern const Row values; //! error
