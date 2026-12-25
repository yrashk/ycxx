// N3096 6.2.3. The tag alone does not introduce an ordinary typedef.
struct Page;
struct Cache {
    Page *entry; //! error:5
};
