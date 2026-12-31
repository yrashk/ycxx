// N3096 6.2.7 and 6.7.2.3. A forward tag and matching definitions denote one type.
struct Frame;
struct Frame { int length; char text[]; };
struct Frame { int length; char text[]; };
struct Link { struct Frame *next; };
