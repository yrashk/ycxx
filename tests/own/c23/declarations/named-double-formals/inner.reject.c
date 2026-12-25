// N3220 6.7.7.2 and 6.7.7.4. Top-level const cannot replace inner const.
typedef struct Node Item;
int take(Item *const *slot);
int take(struct Node **const slot) //! error:5
{
    return 0;
}
