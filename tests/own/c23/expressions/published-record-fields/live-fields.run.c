// N3096 6.3.2.1, 6.5.2.3 and 6.5.9. Each call observes the current stored values.
// PEER: live-fields-observer.cpp
// EXIT: 0
struct Board {
    int start;
    int *link;
    int count;
};

struct Board board = {};

int read_count(void) {
    return board.count;
}

int is_ready(void) {
    return board.start == 13;
}

int has_link(void) {
    return board.link != 0;
}

int check_board(void);

int main(void) {
    return check_board();
}
