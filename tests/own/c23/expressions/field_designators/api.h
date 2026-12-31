struct Range { int low; int high; int step; int limit; };

int inspect_ranges(struct Range *local, struct Range *literal);
int submit(int n);
