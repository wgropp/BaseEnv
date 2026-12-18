#include "benvconf.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mpi.h"
#include "benvutil.h"
#include "benvmem.h"
#include "seq.h"
#include "pingtst.h"

/* These are support routines use by both the pingpong and vectest programs */

/* Temp for debugging */
void printDoubleArray(FILE *fp, const double *mem, int n)
{
    for (int i=0; i<n; i++) {
	fprintf(fp, "%e, ", mem[i]);
    }
    fputc('\n', fp);
}

/* Check the received data is correct */
void checkData(int checkData, int checkOnHost, int checkSync, int stride,
	       MemObj_t *morecv, int srcrank, int destrank, int trial,
	       long msglen)
{
    int wrank, lstart, rc=0;
    double incr = 1.0 * stride;

    MPI_Comm_rank(MPI_COMM_WORLD, &wrank);

    /* Ignore ranks without data */
    if (wrank != srcrank && wrank != destrank) return;

    /* Handle options of where the check is performed */
    if (checkSync) BENV_SeqBegin(MPI_COMM_WORLD);
    if (wrank == srcrank) lstart = destrank;
    else                  lstart = srcrank;
    /* Allow both check on device and check on host */
    if (checkData) {
	/* Check against the other process */
	rc = BENV_MemCheckValue1D(morecv, 2*msglen, lstart*msglen, 0,
				  msglen, 0.0, incr);
	if (rc > 0) {
	    fprintf(stderr, "Error found in check on device:\n");
	    reportOnErrorValue(morecv, rc, msglen, trial);
	}
    }
    if (checkOnHost) {
	rc = BENV_MemCheckValue1DWithHost(morecv, 2*msglen, lstart*msglen, 0,
					  msglen, 0.0, incr);
	if (rc > 0) {
	    fprintf(stderr, "Error found in check on host:\n");
	    reportOnErrorValue(morecv, rc, msglen, trial);
	}
    }
    if (checkSync) BENV_SeqEnd(MPI_COMM_WORLD);
}

void reportOnErrorValue(MemObj_t *mo, int rc, long msglen, int trial)
{
    int low, nval, wrank;
    double *lmem;

    MPI_Comm_rank(MPI_COMM_WORLD, &wrank);
    fprintf(stderr, "For msglen = %ld and trial = %d\n",
	    msglen, trial);
    fprintf(stderr, "[%d] recv buffer value incorrect at %d\n",
	    wrank, rc - 1);
    low = rc-3;
    if (low < 0) low = 0;
    nval = 7;
    if (low+nval > msglen) nval = msglen-low;
    /* Need to copy memory if on device */
    if (mo->t != MEMOBJ_MALLOC) {
	lmem = (double *)malloc(nval * sizeof(double));
	mo->memfromdev(lmem, (double*)(mo->memptr) + low,
		       nval*sizeof(double));
    }
    else {
	lmem = (double *)(mo->memptr) + low;
    }
    for (int i=low; i<low+nval; i++)
	fprintf(stderr, "mem[%d]\t", i);
    fputc('\n', stderr);
    printDoubleArray(stderr, lmem, nval);
    if (mo->t != MEMOBJ_MALLOC) {
	free(lmem);
    }
}
