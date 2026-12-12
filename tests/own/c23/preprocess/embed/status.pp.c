// PP-EXPECT: int c23_embed_statuses[] = { 0, 2, 1, 2 };

#if __has_embed("c23-embed-deliberately-absent-3425.txt") != __STDC_EMBED_NOT_FOUND__
#error a missing resource must report __STDC_EMBED_NOT_FOUND__
#endif
#if __has_embed("empty.txt") != __STDC_EMBED_EMPTY__
#error a zero-width resource must report __STDC_EMBED_EMPTY__
#endif
#if __has_embed("payload.txt") != __STDC_EMBED_FOUND__
#error a nonempty resource must report __STDC_EMBED_FOUND__
#endif
#if __has_embed("payload.txt" limit(0)) != __STDC_EMBED_EMPTY__
#error limit(0) must report __STDC_EMBED_EMPTY__ for a resource that exists
#endif

int c23_embed_statuses[] = { __STDC_EMBED_NOT_FOUND__, __STDC_EMBED_EMPTY__,
                              __STDC_EMBED_FOUND__, __STDC_EMBED_EMPTY__ };
