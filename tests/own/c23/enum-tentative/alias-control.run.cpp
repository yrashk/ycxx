// [dcl.enum], [basic.link] and [basic.start.static].
// EXIT: 0
enum Level : int { Low = -1, Normal = 0, High = 2 };
typedef enum Level Reading;
Reading sample;
extern enum Level sample;

int main(void) {
    if (sample != Normal) return 1;
    sample = Low;
    return sample != -1;
}
