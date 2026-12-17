#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "tarray.h"
#include "benvutil.h"

int main(int argc, char **argv)
{
    int i, n0, n1, n2, i0, i1, i2, sz;
    int si[3], ei[3];
    TActx *ta;
    FILE *fp;
    double *dmin, *dmax, *davg, *dq;
    int    *rows;
    double val;
    const char *fname=0;

    /* Get command line options */
    n0 = 3;
    n1 = 4;
    n2 = 5;
    for (i=1; i<argc; i++) {
	if (strcmp(argv[i], "-ofile") == 0) {
	    i++;
	    fname = argv[i];
	}
	else if (strcmp(argv[i], "-n0") == 0) {
	    i++;
	    BENV_ArgGetint(i, argc, argv, &n0);
	}
	else if (strcmp(argv[i], "-n1") == 0) {
	    i++;
	    BENV_ArgGetint(i, argc, argv, &n1);
	}
	else if (strcmp(argv[i], "-n2") == 0) {
	    i++;
	    BENV_ArgGetint(i, argc, argv, &n2);
	}
	else {
	    fprintf(stderr, "Unrecognized argument %s\n", argv[i]);
	    return 1;
	}
    }

    /* Create the array n0=# of different tests, n1=# of different test sizes,
       n2=# of trials*/
    ta = BENV_TAInit(n0, n1, n2);
    if (!ta) {
	fprintf(stderr, "TAInit returned null!");
	return 1;
    }

    /* Fill it with data */
    val = 0;
    for (i0=0; i0<n0; i0++) {
	for (i1=0; i1<n1; i1++) {
	    for (i2=0; i2<n2; i2++) {
		BENV_TASetVal3(ta, i0, i1, i2, val);
		val += 1.0;
	    }
	}
    }

    /* Test the raw print */
    if (!fname) fname = "tarray.dat";
    fp = fopen(fname, "w");
    if (!fp) {
	fprintf(stderr, "Unable to open %s for output!\n", fname);
	return 1;
    }
    fprintf(fp, "Data is %d x %d x %d\n", n0, n1, n2);
    fprintf(fp,"Print raw:\n");
    BENV_TAPrintRaw(fp, ta);

    /* Analyze the data: Extract max, min, and average */
    sz = n0*n1;
    dmin = (double *)malloc(sz*sizeof(double));
    dmax = (double *)malloc(sz*sizeof(double));
    davg = (double *)malloc(sz*sizeof(double));
    dq   = (double *)malloc(sz*5*sizeof(double));
    rows = (int *)malloc(n1*sizeof(int));
    if (!dmin || !dmax || !davg || !dq || !rows) {
	fprintf(stderr, "Unable to allocate arrays of %d doubles or %d ints\n",
		sz, n1);
	return 1;
    }
    /* Set the default row labels */
    rows[0] = 1;
    for (i=1; i<n1; i++) rows[i] = rows[i-1]*2;

    si[0] = 0; si[1] = 0; si[2] = 0;
    ei[0] = n0-1; ei[1] = n1-1; ei[2] = n2-1;
    BENV_TAExtractData(ta, BENV_TA_MIN, si, ei, dmin);
    BENV_TAExtractData(ta, BENV_TA_MAX, si, ei, dmax);
    BENV_TAExtractData(ta, BENV_TA_AVG, si, ei, davg);
    fprintf(fp, "Tmin:\n");
    BENV_UtilPrintDouble2D(fp, ei[1]-si[1]+1, ei[0]-si[0]+1, "%.0f\t", 1,
			   rows, dmin);
    fprintf(fp, "Tmax:\n");
    BENV_UtilPrintDouble2D(fp, ei[1]-si[1]+1, ei[0]-si[0]+1, "%.0f\t", 1,
			   rows, dmax);
    fprintf(fp, "Tavg:\n");
    BENV_UtilPrintDouble2D(fp, ei[1]-si[1]+1, ei[0]-si[0]+1, "%.2f\t", 1,
			   rows, davg);
    /* Extract quartiles */
    BENV_TAExtractQuartiles(ta, si, ei, dq);
    fprintf(fp, "quartiles:\n");
    /* FIXME: REVIEW THIS ONE */
    BENV_UtilPrintDouble2D(fp, ei[0]-si[0]+1, 5*(ei[1]-si[1]+1), "%.2f\t",
			   0, 0, dq);

    /* Use a partial slice */
    si[0] = 1; si[1] = 1; si[2] = 1;
    ei[0] = n0-1; ei[1] = n1-1; ei[2] = n2-1;
    fprintf(fp, "Use slice of data [%d,%d]x[%d,%d]x[%d,%d]\n",
	    si[0], ei[0], si[1], ei[1], si[2], ei[2]);
    BENV_TAExtractData(ta, BENV_TA_MIN, si, ei, dmin);
    BENV_TAExtractData(ta, BENV_TA_MAX, si, ei, dmax);
    BENV_TAExtractData(ta, BENV_TA_AVG, si, ei, davg);
    fprintf(fp, "Tmin:\n");
    BENV_UtilPrintDouble2D(fp, ei[1]-si[1]+1, ei[0]-si[0]+1, "%.0f\t", 1,
			   rows+1, dmin);
    fprintf(fp, "Tmax:\n");
    BENV_UtilPrintDouble2D(fp, ei[1]-si[1]+1, ei[0]-si[0]+1, "%.0f\t", 1,
			   rows+1, dmax);
    fprintf(fp, "Tavg:\n");
    BENV_UtilPrintDouble2D(fp, ei[1]-si[1]+1, ei[0]-si[0]+1, "%.2f\t", 1,
			   rows+1, davg);

    /* Extract quartiles */
    BENV_TAExtractQuartiles(ta, si, ei, dq);
    fprintf(fp, "quartiles:\n");
    /* FIXME: REVIEW THIS ONE */
    BENV_UtilPrintDouble2D(fp, ei[0]-si[0]+1, 5*(ei[1]-si[1]+1), "%.2f\t",
			   0, 0, dq);

    /* Example of creating quartiles for each of n0 tests */
    si[0] = 0; si[1] = 0; si[2] = 0;
    ei[0] = n0-1; ei[1] = n1-1; ei[2] = n2-1;
    fprintf(fp, "Results for each of %d tests:\n", n0);
    for (i=0; i<n0; i++) {
	si[0] = i; ei[0] = i;
	BENV_TAExtractQuartiles(ta, si, ei, dq);
	fprintf(fp, "quartiles for %d:\n", i);
	BENV_UtilPrintDouble2D(fp, ei[1]-si[1]+1, 5, "%.2f\t", 0, 0, dq);
    }

    /* Free and exit */
    BENV_TAFree(ta);
    free(dmin);
    free(dmax);
    free(davg);
    free(dq);

    return 0;
}
