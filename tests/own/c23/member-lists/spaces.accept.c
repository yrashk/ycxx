// N3220 6.2.3p1 and 6.7.9p3. A member name cannot hide the ordinary typedef name.
typedef int Index;
struct Window {
    Index Index, positions[3];
    Index limit;
};
