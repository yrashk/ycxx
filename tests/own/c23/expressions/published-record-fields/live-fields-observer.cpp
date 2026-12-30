struct Board {
    int start;
    int *link;
    int count;
};

extern "C" {
    extern Board board;
    int read_count();
    int is_ready();
    int has_link();
}

extern "C" int check_board() {
    if (read_count() != 0 || is_ready() != 0 || has_link() != 0)
        return 1;
    board.start = 13;
    board.link = &board.start;
    board.count = -42;
    if (read_count() != -42 || is_ready() != 1 || has_link() != 1)
        return 2;
    board.start = 14;
    board.link = nullptr;
    board.count = 13;
    if (read_count() != 13 || is_ready() != 0 || has_link() != 0)
        return 3;
    return 0;
}
