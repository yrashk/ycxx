// N3220 6.2.3p1 and 6.7.9p3. The result uses the ordinary name and the argument uses the tag.
struct Result;
typedef struct Reply Result;
Result *translate(struct Result *request);
struct Reply *translate(struct Result *);
