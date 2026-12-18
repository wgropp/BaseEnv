void checkData(int checkData, int checkOnHost, int checkSync, int stride,
	       MemObj_t *morecv, int, int, int, long msglen);
void printDoubleArray(FILE *fp, const double *mem, int n);
void reportOnErrorValue(MemObj_t *mo, int rc, long msglen, int trial);
