/*
 * Copyright (C) by University of Illinois 2025
 */
#include "benvconf.h"
#include <stdlib.h>
#include <stdio.h>
#include "mpi.h" // benvutil.h needs mpi.h or NO_MPI_INCLUDE
#include "benvutil.h"
#include "tarray.h"
#include "arrindex.h"

static int dcmp(const void *a, const void *b);

/*@ BENV_TAInit - Create a timing array object

Input Parameters:
. n1, n2, n3 - Size of array in each dimension. These are ordered as
 (test-type, test-parameter, trial). I.e., if there are two test types,
 such as a blocking and nonblocking ping-pong, 'n1' is 2. If there are 10
 different message lengths, 'n2' is 10. If each test is run 5 times, 'n3'
 is 5.

Return Value:
A time array context. Null if an error occurs.

Notes:
This is a simplified version of 'BENV_TAInit' for the common case of 2
independent variables (e.g., message size and number of processes) and
1 for the number of test trials.

See also:
BENV_TAInit
 @*/
TActx *BENV_TAInit3(int n1, int n2, int n3)
{
    TActx *ta;
    int dims[3];

    dims[0] = n1;
    dims[1] = n2;
    dims[2] = n3;
    ta = BENV_TAInit(3, dims);
    return ta;
}

/*@ BENV_TAInit - Create a timing array object

Input Parameters:
+ ndims - Number of dimensions for the timing array.
- dims - Array of size 'ndims' of the dimenions

Return Value:
A time array context. Null if an error occurs.

Notes:
'dims' gives the size of the timing array in each dimension. These are
ordered as (test-types, test-parameters, trial). I.e., if there are
two test types, such as a blocking and nonblocking ping-pong, 'dims[0]' is
2. If there are 10 different message lengths, 'dims[1]' is 10. If each test
is run 5 times, 'dims[2]' is 5. In order to use other TA routines to
analyze the data in the timing array, 'dims[ndims-1]' must be the
number of trials for each test.

Most of the analysis routines are designed for 'ndims==3'. Routines
for other values of 'ndims', such as 'ndims==5' used in the pio I/O
benchmark program, are a work in progress.

See also:
BENV_TAInit3
 @*/
TActx *BENV_TAInit(int ndims, int dims[])
{
    TActx *ta;
    size_t dimprod=1;

    if (ndims > MAX_TA_DIMS) {
	fprintf(stderr, "", ndims, MAX_TA_DIMS);
	return 0;
    }
    ta = (TActx *)malloc(sizeof(TActx));
    if (!ta) BENVi_MallocErr("TActx", 1, "TAInit");
    ta->ndims = ndims;
    for (int i=0; i<ndims; i++) {
	ta->dims[i] = dims[i];
	dimprod *= dims[i];
    }
    ta->data = (double *)malloc(dimprod*sizeof(double));
    if (!ta->data) BENVi_MallocErr("TActx.data", dimprod, "TAInit");

    return ta;
}

/*@ BENV_TAFree - Free a timing array context

Input Parameter:
. ta - Timing array context created with 'BENV_TAInit'
@*/
void BENV_TAFree(TActx *ta)
{
    if (!ta) return;
    if (ta->data) free(ta->data);
    free(ta);
}

/*@ BENV_TASetVal3 - Store a value in a timing array

Input Parameters:
+ ta - Timing array context
. n1,n2,n3 - indices of the element to store
- val - value to store

.N returnvalue
  @*/
int BENV_TASetVal3(TActx *ta, int n1, int n2, int n3, double val)
{
    /* Check in range */
    if (ta->ndims != 3) {
	fprintf(stderr, "TASetVal3 called with timearray of wrong dimension - is %d, should be 3\n", ta->ndims);
	return 1;
    }
    if (n1 < 0 || n1 >= ta->dims[0] ||
	n2 < 0 || n2 >= ta->dims[1] ||
	n3 < 0 || n3 >= ta->dims[2]) {
	fprintf(stderr, "TASetVal3 at (%d,%d,%d) out of range (%d,%d,%d)\n",
		n1, n2, n3, ta->dims[0], ta->dims[1], ta->dims[2]);
	return 1;
    }
    ta->data[idx3(n1,n2,n3,ta->dims[0],ta->dims[1],ta->dims[2])] = val;
    return 0;
}

/*@ BENV_TASetVal5 - Store a value in a timing array with 5 dimensions

Input Parameters:
+ ta - Timing array context
. n1,n2,n3,n4,n5 - indices of the element to store
- val - value to store

.N returnvalue
  @*/
int BENV_TASetVal5(TActx *ta, int n1, int n2, int n3, int n4, int n5,
		   double val)
{
    /* Check in range */
    if (ta->ndims != 5) {
	fprintf(stderr, "TASetVal5 called with timearray of wrong dimension - is %d, should be 5\n", ta->ndims);
	return 1;
    }
    if (n1 < 0 || n1 >= ta->dims[0] ||
	n2 < 0 || n2 >= ta->dims[1] ||
	n3 < 0 || n3 >= ta->dims[2] ||
	n4 < 0 || n4 >= ta->dims[3] ||
	n5 < 0 || n5 >= ta->dims[4]) {
	fprintf(stderr, "TASetVal5 at (%d,%d,%d,%d,%d) out of range (%d,%d,%d,%d,%d)\n",
		n1, n2, n3, n4, n5, ta->dims[0], ta->dims[1], ta->dims[2],
		ta->dims[3], ta->dims[4]);
	return 1;
    }
    ta->data[idx5(n1,n2,n3,n4,n5,ta->dims[0],ta->dims[1],ta->dims[2],ta->dims[3],ta->dims[4])] = val;
    return 0;
}

/*@ BENV_TAFindQuartiles - Given an array of data, find the quartiles

Input Parameters:
+ n - Number of elements
. stride - stride between elements (1 for contiguous elements)
- vals - array of values

Output Parameter:
. quartiles - contains the min, first, second, third quartile, and max, in that
 order.

.N returnvalue

Notes:
Quartiles are defined as the values such that 1/4 of the elements of 'vals'
are in each quartile. If there are an odd numebr of elements, the quartile
value is the element of 'vals' that divides two uartiles. If there are an
even number of elements, the quartile value is the arithmetic average of the
values that are just below and above the quartile break. For example, if 'vals'
contained '1,2,3,4,5,6', the quartiles are '1,2,3.5,5,6' (including the min and
max values as the first and last values in the 'quartiles' array).

The 'stride' value allows this routine to work on a multidimensional array
of value, accessing a single, non-contiguous dimension.
  @*/
int BENV_TAFindQuartiles(int n, int stride, const double *vals,
			 double quartiles[5])
{
    int    i, m;
    double *svals;

    /* First, copy the values into a array for sorting */
    svals = (double *)malloc(n*sizeof(double));
    if (!svals) { return -1;}
    for (i=0; i<n; i++) {
	svals[i] = *vals;
	vals += stride;
    }

    qsort(svals, n, sizeof(double), dcmp);

    quartiles[0] = svals[0];     /* min value */
    quartiles[4] = svals[n-1];   /* max value */
    /* Median */
    if (n & 0x1) { /* n is Odd */
	quartiles[2] = svals[n/2];
	m = n/2 +1;
    }
    else {
	quartiles[2] = (svals[n/2-1] + svals[n/2])/2.0;
	m = n/2;
    }
    /* Q1 and Q3 */
    if (m & 0x1) {
	quartiles[1] = svals[m/2];
	quartiles[3] = svals[n/2 + m/2];
    }
    else {
	quartiles[1] = (svals[m/2-1] + svals[m/2])/2.0;
	quartiles[3] = (svals[n/2+m/2-1] + svals[n/2+m/2])/2.0;
    }

    free(svals);
    return 0;
}

/*@
    BENV_TAPrintRaw - Output the timearray data as is

Input Parameters:
+ fp - FILE pointer for output
- ta - Timearray context

  @*/
int BENV_TAPrintRaw(FILE *fp, TActx *ta)
{
    /* Organize as 2-d tables, 1 for each type */
    for (int i0=0; i0<ta->dims[0]; i0++) {
	for (int i1=0; i1<ta->dims[1]; i1++) {
	    for (int i2=0; i2<ta->dims[2]; i2++) {
		/* Note that this should be consecutive elements of ta->data */
		fprintf(fp, "%.3e\t",
			ta->data[idx3(i0,i1,i2,
				      ta->dims[0],ta->dims[1],ta->dims[2])]);
	    }
	    fputc('\n', fp);
	}
	fputc('\n', fp);
    }
    return 0;
}

/* Extract data from a timing array, reducing over the trials */
/* Reduces over the 3rd dimension (typically the number of trials.
   si and ei allow an arbitrary slice of the data, including subsets of the
   number of trials. For example s[2]=1 and ei[2] = ntrials-1 ignores the first
   trial (e.g., do a warm start for the timing).
*/
/*@ BENV_TAExtractData - Extract data from a timing array

Input Parameter:
+ ta - Timing array
. r - Reduction operation to perform on the timing array data
. si - Starting index for data to use from the timing array, in each dimension
- ei - Ending index for data to use from the timing array, in each dimension

Output Parameter:
. d - Array of extracted data

Notes:
Reduces the timing data across the trials using a 'TAreduce' operator. These
are
.n BENV_TA_MIN - the minimum time
.n BENV_TA_MAX - the maximum time
.n BENV_TA_AVG - the average time
.n
Note that 'BENV_TAExtractQuartiles' can be used to gather more information
about the timing data; quartiles include the min, max, and median.
  @*/
int BENV_TAExtractData(TActx *ta, TAreduce r, int si[], int ei[], double *d)
{
    int n0, n1, n2, i;
    int rc=0;

    /* Check si and ei are in range */
    for (i=0; i<3; i++) {
	if (si[i] < 0 || ei[i] < 0 || si[i] >= ta->dims[i] ||
	    ei[i] >= ta->dims[i]) {
	    rc++;
	}
	if (si[i] > ei[i]) {
	    rc++;
	}
	if (rc > 0) {
	    return rc;
	}
    }

    n0 = ei[0] - si[0] + 1;
    n1 = ei[1] - si[1] + 1;
    n2 = ei[2] - si[2] + 1;
    /* Extract data */
    for (int i0=si[0]; i0<=ei[0]; i0++) {
	for (int i1=si[1]; i1<=ei[1]; i1++) {
	    double rval=0;
	    if (r == BENV_TA_MIN) rval = 1.e10;
	    for (int i2=si[2]; i2<=ei[2]; i2++) {
		double cval = ta->data[idx3(i0,i1,i2,
				      ta->dims[0],ta->dims[1],ta->dims[2])];
		//printf("ta[%d,%d,%d] = %.2e\n", i0, i1, i2, cval);
		switch (r) {
		case BENV_TA_MIN: if (cval < rval) rval = cval; break;
		case BENV_TA_MAX: if (cval > rval) rval = cval; break;
		case BENV_TA_AVG: rval += cval;
		}
	    }
	    if (r == BENV_TA_AVG) rval /= n2;
	    d[idx2(i0-si[0],i1-si[1],n0,n1)] = rval;
	    //printf("d[%d,%d] = %.2e\n", i0-si[0], i1-si[1], rval);
	}

    }
    return 0;
}
/*@ BENV_TAExtractQuartiles - Extract data quartiles from a timing array

Input Parameter:
+ ta - Timing array
. si - Starting index for data to use from the timing array, in each dimension
- ei - Ending index for data to use from the timing array, in each dimension

Output Parameter:
. dq - Array of extracted quartile data

Notes:
The quartiles are stored in the same order as 'BENV_TAFindQuartiles'

  @*/
int BENV_TAExtractQuartiles(TActx *ta, int si[], int ei[], double *dq)
{
    int n0, n1, n2, i;
    int rc=0;
    /* Check si and ei are in range */
    for (i=0; i<3; i++) {
	if (si[i] < 0 || ei[i] < 0 || si[i] >= ta->dims[i] ||
	    ei[i] >= ta->dims[i]) {
	    rc++;
	}
	if (si[i] > ei[i]) {
	    rc++;
	}
	if (rc > 0) {
	    return rc;
	}
    }

    n0 = ei[0] - si[0] + 1;
    n1 = ei[1] - si[1] + 1;
    n2 = ei[2] - si[2] + 1;
    /* Extract data */
    for (int i0=si[0]; i0<=ei[0]; i0++) {
	for (int i1=si[1]; i1<=ei[1]; i1++) {
	    BENV_TAFindQuartiles(n2, 1,
			 ta->data +
			 idx3(i0,i1,0,ta->dims[0],ta->dims[1],ta->dims[2]),
 			 dq + idx3(i0-si[0],i1-si[1],0,n0,n1,5));
	}
    }
    return 0;
}

/* Internal routines */

static int dcmp(const void *a, const void *b)
{
    double av = *(double*)a, bv = *(double *)b;
    if (av == bv) return 0;
    if (av < bv) return -1;
    return 1;
}

