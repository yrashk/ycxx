struct Plan {
    int limit;
    int enabled;
};

struct Plan *lookup(int);
void visit(int);
int run_plan(int);
int plan_limit(int);
