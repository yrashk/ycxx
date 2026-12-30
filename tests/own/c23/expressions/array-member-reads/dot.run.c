// N3096 6.5.2.1p2 and 6.5.2.3p3. Read the selected int once.
struct Scores { int tag; int points[3]; };

int score(int index) {
    struct Scores s = {};
    s.tag = 19;
    s.points[1] = -23;
    s.points[2] = 51;
    int value = s.points[index++];
    if (index != 2) return 1;
    return value != -23;
}

int main(void) {
    return score(1);
}
