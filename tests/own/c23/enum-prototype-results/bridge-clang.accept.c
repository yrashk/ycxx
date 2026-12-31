// N3220 6.2.7 and 6.7.7.4. Clang keeps the compatible integer result.
// FLAGS: -fcompat=clang -pedantic-errors
// XFAIL: gcc #4511 GCC retains the enum result and rejects the second distinct enum.
enum Balance { debit = -17, credit = 5 };
enum Movement { down = -8, up = 12 };
typedef enum { closed = 0, open = 1 } Gate;
typedef enum { initial = 4, final = 15 } Stage;

int account(void);
enum Balance account(void);
enum Movement account(void);

int direction(void);
enum Movement direction(void);
enum Balance direction(void);

enum Balance amount(void);
int amount(void);
enum Movement amount(void);

enum Movement displacement(void);
int displacement(void);
enum Balance displacement(void);

unsigned int status(void);
Gate status(void);
Stage status(void);

unsigned int progress(void);
Stage progress(void);
Gate progress(void);

Gate access_mode(void);
unsigned int access_mode(void);
Stage access_mode(void);

Stage phase(void);
unsigned int phase(void);
Gate phase(void);
