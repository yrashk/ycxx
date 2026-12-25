// N3096 6.7p3 and 6.7.6.3. The pointed-to qualifiers differ after adjustment.
typedef int Scan(const int data[4]);
typedef int Scan(int *); //! error:13
