typedef int GroveCallback(int);
struct Grove {
    GroveCallback *call;
};
