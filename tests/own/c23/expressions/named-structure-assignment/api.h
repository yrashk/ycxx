struct Row {
    int before;
    int values[3];
    int after;
};

int populate(struct Row *src);
int inspect(struct Row *dst, struct Row *src);
int copy_rows(void);
