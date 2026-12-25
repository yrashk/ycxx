// N3220 6.2.7 and 6.7.7.2. Completing the referent preserves its identity.
struct Segment;
struct Map { struct Segment **slot; };
struct Segment { int position; };
struct Map { struct Segment * *slot; };
