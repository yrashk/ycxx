// N3096 6.8.5.3. The first expression runs once, the step follows continue.
int main(void) {
    int visits = 0;
    int score = 0;
    for (1 && ++score; visits < 3; !visits || ++score, visits == 2 ? ++score : 0) {
        ++visits;
        if (visits == 2) continue;
        if (visits == 3 && score != 4) return 1;
    }
    return score != 5;
}
