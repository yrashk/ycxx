// PP-EXPECT: int c23_hosted = 1;

#if !defined(__STDC__) || __STDC__ != 1
#error C mode must predefine __STDC__ as 1
#endif

#if !defined(__STDC_VERSION__) || __STDC_VERSION__ != 202311L
#error C23 mode must predefine __STDC_VERSION__ as 202311L
#endif

#ifdef __cplusplus
#error C mode must leave __cplusplus undefined
#endif

int c23_hosted = __STDC_HOSTED__;
