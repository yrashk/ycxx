struct Frame {
    unsigned int channel : 3, : 2, level : 7, : 0, group : 5, full;
    signed int delta : 9, *anchor, offset : 6, lanes[2], last : 5, end;
};

unsigned long frame_size(void);
int read_header(const struct Frame *p);
int read_body(const struct Frame *p);
int matches(struct Frame *p, int *target);
