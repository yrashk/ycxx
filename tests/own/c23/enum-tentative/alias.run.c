// N3096 6.7.2.2p16 and 6.9.2.
// EXIT: 0
enum Level : int { Low = -1, Normal = 0, High = 2 };
typedef enum Level Reading;
Reading sample;
enum Level sample;

int main(void) {
    if (sample != Normal) return 1;
    sample = Low;
    return sample != -1;
}
