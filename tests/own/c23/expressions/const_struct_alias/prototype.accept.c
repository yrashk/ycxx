// N3096 6.2.7, 6.7.3 and 6.7.8. Completing the tag preserves the qualified alias.
struct Window;
typedef const struct Window View;
typedef View Saved;
void read_window(View *);
struct Window { long serial; };
void read_window(Saved *);
void read_window(const struct Window *);
