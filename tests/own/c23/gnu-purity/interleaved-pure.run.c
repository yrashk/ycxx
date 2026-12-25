// EXIT: 42
#define READ_CONTRACT __attribute__((__nothrow__, __pure__(), __nonnull__(1)))
int read_rating(const int *point) READ_CONTRACT;
int read_rating(const int *point);
int read_rating(const int *point) { return *point; }

int independently_declared(int factor) __attribute__((pure));
int independently_declared(int factor);

int main(void) { int rating = 42; return read_rating(&rating); }
