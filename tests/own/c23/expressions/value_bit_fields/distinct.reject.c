// N3096 6.2.7 and 6.7.6.3. Matching widths do not make two tags compatible.
struct North { signed int code : 13; unsigned int gate : 7; };
struct South { signed int code : 13; unsigned int gate : 7; };
int inspect(struct North);
int inspect(struct South value) { return value.code; } //! error:5
