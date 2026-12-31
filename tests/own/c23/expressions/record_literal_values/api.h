struct Change { int base; int delta; };

int accept_change(struct Change item);
int submit_change(int n);
int apply_change(int n);
