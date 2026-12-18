/* -*- Mode: C; c-basic-offset:4 ; -*- */
/*
 * Copyright (C) by University of Illinois 2026
 */

/* Collective Print routines.
   These check for common strings and for patterns in integers, combining
   output into simpler, more consise output (with an option to not combine
   an not operate collectively).
*/
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "mpi.h"
#include "benvconf.h"
#include "benvutil.h"
#include "benvdbg.h"
#include "benvmpiutil.h"

CDBGFCALLDECL;

/* All routines are collective. */

int BENV_CollPrintStr(FILE*fp, MPI_Comm comm, int croot, const char *str)
{
    int crank, rc;

    CDBGFCALLENTER;
    MPI_Comm_rank(comm, &crank);
    /* Compute a hash of the string to check */
    /* Source: https://github.com/aappleby/smhasher/blob/master/src/Hashes.cpp
       see also
       https://stackoverflow.com/questions/7666509/hash-function-for-string
     */
    unsigned int h=0;  /* Prefer uint32_t */
    const char *p=str;
    for (; *p; ++p) {
        h ^= *p;
        h *= 0x5bd1e995;
        h ^= h >> 15;
    }
    rc = BENV_CheckSameInts(comm, &h, 1);
    if (rc != 0) {
	// strings are not the same on all processes.
	/* FIXME: Split comm on hash, store as attribute. Newline will
	   free that new communicator */
	fprintf(stderr, "%s: different strings!\n", __func__);
    }

    /* If the hash values are not identical, split the communicator */

    if (crank == croot) {
	fputs(str, fp);
    }

    CDBGFCALLEXIT;
    return 0;
}

int BENV_CollPrintInt(FILE *fp, MPI_Comm comm, int croot, int v)
{
    int *varr, crank, csize, rc, val, nc;

    CDBGFCALLENTER;
    MPI_Comm_rank(comm, &crank);
    MPI_Comm_size(comm, &csize);
    /* Gather the int to the root of comm, compress, and print */
    if (crank == croot) {
	varr = (int *)malloc(csize * sizeof(int));
	if (!varr) {return 0;}
    }
    else varr = 0;
    MPI_Gather(&v, 1, MPI_INT, varr, 1, MPI_INT, croot, comm);
    if (crank == croot) {
	intlistPtr ilist;
	char *lstr;
	ilist = BENV_UtilCompressIntList(csize, varr, 0);
	/* Check for simple list */
	rc = BENV_UtilIntListIsSimple(ilist, &val, &nc);
	if (rc == 0 && nc == csize) {
	    fprintf(fp, "%d", val);
	}
	else {
	    lstr = BENV_UtilIntListToStr(ilist);
	    if (lstr) {
		fputs(lstr, fp);
		free(lstr);
	    }
	    else {
		fprintf(stderr, "IntList returned null string for %d values:",
			csize);
		for (int j=0; j<csize; j++) {
		    fprintf(stderr, "%d,", varr[j]);
		}
		fputc('\n', stderr);
	    }
	}
	BENV_UtilFreeIntList(ilist);
	free(varr);
    }
    CDBGFCALLEXIT;
    return 0;
}

#include <stdarg.h>

/* TODO: A routine that takes a string with %s and %d formats, and
   processes it with the above routines. */
/* BENV_CollPrintFmt(FILE*fp, MPI_Comm comm, int croot, const char *fmt, ...)
   implementation:
   while string left:
       Extract string until % (look for %% or is it \%)
           if %s, add to string, continue
       coll print string
       if at %d
           coll print int
       advance through string
 */
int BENV_CollPrintFmt(FILE*fp, MPI_Comm comm, int croot, const char *fmt, ...)
{
    va_list ap;
    int rc=0;
    const char *p=fmt, *cp;
    char *curstr=0;

    CDBGFCALLENTER;
    if (!p) {
	/* Format is null. Nothing to do but exit */
	return 0;
    }

    va_start(ap,fmt);
    while (*p) {
	char fchar;
	int  ival;
	size_t slen;
	char *sval, *p1;
	/* Skip string until we find a format specifier */
	cp = p;
	while (*cp && *cp != '%') cp++;
	/* Process the string so far */
	slen = cp - p;
	if (slen > 0) {
	    curstr = (char *)malloc((slen + 1)*sizeof(char));
	    if (!curstr) {}
	    p1 = curstr;
	    /* Copy to curstr and advance p */
	    while (p < cp) *p1++ = *p++;
	    *p1 = 0;
	    rc = BENV_CollPrintStr(fp, comm, croot, curstr);
	    if (rc) goto fn_end;
	    if (curstr) {
		free(curstr);
		curstr = 0;
	    }
	}

	/* Process the format character (if any) */
	fchar = 0;
	if (*p == '%') {
	    fchar = *++p;
	    if (*p) p++;
	}

	switch (fchar) {
	case 0: break;
	case 's':
	    sval = va_arg(ap, char *);
	    rc = BENV_CollPrintStr(fp, comm, croot, sval);
	    if (rc) goto fn_end;
	    break;
	case 'd':
	    /* FIXME: doesn't handle the string before the %d */
	    ival = va_arg(ap,int);
	    rc = BENV_CollPrintInt(fp, comm, croot, ival);
	    if (rc) goto fn_end;
	    break;
	default: break;
	}
    }
fn_end:
    va_end(ap);
    CDBGFCALLEXIT;
    return rc;
}
