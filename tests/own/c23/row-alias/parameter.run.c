// N3096 6.7.6.3 and 6.7.8. Both aliases denote a pointer to the same row type.
typedef int (*View)[2];
typedef int Row[2];
typedef Row *Link;

int update(View p);
int update(int (*p)[2]);
int update(Link p);
int update(Row *p) {
    p[1][0] += p[0][1];
    return p[1][1];
}

int main(void) {
    int grid[2][2] = {{2, 3}, {5, 7}};
    if (update(grid) != 7) return 1;
    return grid[1][0] != 8;
}
