#ifndef P3_TEST_ASSERT_H
#define P3_TEST_ASSERT_H
#include <stdio.h>
#include <stdlib.h>
#undef assert
#define assert(condition) do { if(!(condition)) { \
 fprintf(stderr,"CHECK expected=%s actual=false FAIL at %s:%d\n",#condition,__FILE__,__LINE__); \
 exit(EXIT_FAILURE); } } while(0)
#endif
