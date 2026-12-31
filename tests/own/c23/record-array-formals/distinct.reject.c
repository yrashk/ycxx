// N3220 6.2.7 and 6.7.3.4. Matching layouts do not identify different tags.
struct Point { int x; };
struct Pixel { int x; };
int locate(struct Point points[2]);
int locate(struct Pixel *); //! error:5
