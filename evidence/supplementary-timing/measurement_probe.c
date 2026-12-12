#include "supp_timing.h"
int main(void) { for(unsigned i=0;i<1000;i++){ supp_mark_t m=supp_begin(i+1,0); supp_end("empty_scope",m); } supp_flush("empty_scope"); return 0; }
