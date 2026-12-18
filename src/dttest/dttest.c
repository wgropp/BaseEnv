#include "benvconf.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mpi.h"
#include "benvutil.h"
#include "ntest.h"
#include "hwdescnew.h"
#include "tarray.h"
#include "getsizes.h"

typedef struct {
    int verbose;     /* Provide more information about the operation of code */
    int debug;       /* Use an artificial mesh topology for debugging */
    int progress;    /* If true, show progress while running tests */
    int printMap;    /* Print the mapping of processes to the topology */
    int nMsgSizes;   /* Number of message sizes provided */
    int nTrials;     /* Repeat the test this many times */
    int stride;      /* Stride for the vector types */
    int outtime;     /* Determines which output data to provide. Bit mask */
    int outquartiles; /* True if quartile information should be output */
    ntestctx_t *nctx;  /* Ntest context */
    int *msgsizes;   /* Message sizes to use */
    char *mapName;   /* Name for the mapping file. Only used on rank 0 */
    char *outName;   /* Name for output file.  If null, use stdout */
    hwdescParms parms;    /* Used to control how the hardware description is
			     determined */
    TAPlotInfo *taparms;
} options_t;

int getOptions(int argc, char **argv, options_t *options);
void printUsage(void);

/*D dttest - Report on the performance of MPI datatypes for vector moves

Command line options:
+ -sizes - Message sizes to use in testing. Can be a range, list, or arithmetic  geometric series
. -stride n - Set the stride between successive elements.
. -o fname - Output file name for performance data
. -pm - Print the process map
. -no\-pm - Do not print process map
. -pname fname - Print the map to file fname
. -ntrials n - Number of times to repeat each test
. -v - Turn on verbose messaging. Multiple '-v' options increase verbosity
. -d - Turn on debugging output
. -tmin - Output the minimum times measured
. -tmax - Output the maximum times measured
. -tavg - Output the average of all times measured
. -quartiles - Output the quartiles for each of the tests
- -progress - Show progress while running test

.N ntestoptions
.N taplotoptions
.N hwdescoptions

  D*/
int main(int argc, char **argv)
{
    int trial, i, lidx, ntrials=10, nlen, provided, wrank, wsize, flag;
    int rsend, rrecv;
    int stride=40; /* Default, more than one cache line */
    options_t options;
    TActx  *timing;
    hwdescCtx *hwc;
    FILE *fp;
    MPI_Comm comm;
    MPI_Datatype type3;

    MPI_Init_thread(&argc, &argv, MPI_THREAD_SINGLE, &provided);

    MPI_Comm_rank(MPI_COMM_WORLD, &wrank);

    /* Process command line */
    getOptions(argc, argv, &options);

    /* Get the msg sizes if defined as an array of values */
    /* We assume that getOptions is executed by all processes, and that
       they get the full command line */
    if (options.nMsgSizes == 0) {
	/* Create the array of values from 1 to 32*1024 by powers of 2 */
	options.msgsizes = BENV_GetSizesMult(1, 32*1024, 2.0,
					     &options.nMsgSizes);
    }

    /* Complete the initialization of the ntest routines */
    BENV_NtestInitPostMPIInit(options.nctx, MPI_COMM_WORLD);
    BENV_NtestInitInfo(options.nctx, options.nMsgSizes);

    /* Determine HW and node/process topology */
    flag = BENV_HWDESC_USE_ALL;
    if (options.debug) {
	flag = BENV_HWDESC_USE_DEBUG;
    }
    if (options.verbose)
	BENV_HwdescCvarSet("debug", 1);
    BENV_HwdescCvarInit();
    BENV_HwdescGetDescGeneral(MPI_COMM_WORLD, flag, &options.parms, &hwc);

    /* Fixme: use hwc->collinfo[0].comm? */
    comm = MPI_COMM_WORLD;
    /* Creating timing data structure */
    timing = BENV_TAInit3(3, options.nMsgSizes, ntrials);

    /* Establish who sends and who receives */
    /* to start, just use rank 0 and 1 */
    rsend = 0;
    rrecv = 1;

    /* Confirm exactly two processes */
    MPI_Comm_size(MPI_COMM_WORLD, &wsize);
    if (wsize != 2) {
	if (wrank == 0) {
	    fprintf(stderr, "dttest requires exactly two processes (found %d)!\n",
		    wsize);
	    fflush(stderr);
	    MPI_Abort(MPI_COMM_WORLD, 1);
	}
    }

    /* Run tests and gather timing data:
       Collect information on different approaches:
       1. user code to pack/unpack
       2. subarray
       3. resized element for strided copy
       Tests are run multiple times because experience shows that the
       results are not idential from one run to the next.
    */
    /* One advantage of the resized type is it can be used for any
       number of elements */
    MPI_Type_create_resized(MPI_DOUBLE, 0, stride*sizeof(double), &type3);
    MPI_Type_commit(&type3);
    for (trial=0; trial<ntrials; trial++) {
	/* Each test is run ntrials times */
	if (options.progress && wrank == 0) {
	    fprintf(stdout, "Trial %d\n", trial);fflush(stdout);
	}

	for (lidx=0; lidx<options.nMsgSizes; lidx++) {
	    double t0, *buf1, *buf2, *buf3;
	    int    niter, ii;
	    MPI_Datatype type2;

	    /* Allocate memory for data, both source/dest and local buffer */
	    nlen = options.msgsizes[lidx];
	    /* Sanity check on total size */
	    if ((long)nlen*(long)stride > (long)1000000000) {
		if (wrank == 0) {
		    fprintf(stderr, "Skipping message length %d because required buffer is too long\n", nlen);fflush(stderr);
		}
		/* Skip this size and the future sizes */
		break;
	    }
	    if (options.progress && wrank == 0) {
		fprintf(stdout, "Message size %d\n", nlen);
		fflush(stdout);
	    }
	    /* Actual size needed for buf1 and buf2 is (1 + (nlen-1)*stride)*
	       sizeof(double) */
	    buf1 = (double *)malloc(nlen*stride*sizeof(double));
	    buf2 = (double *)malloc(nlen*stride*sizeof(double));
	    buf3 = (double *)malloc(nlen*sizeof(double));
	    if (!buf1 || !buf2 || !buf3) {
		fprintf(stderr, "Could not allocate %d words\n", nlen*stride);
		fflush(stderr);
		MPI_Abort(MPI_COMM_WORLD, 1);
	    }

	    /* Create the datatypes */
	    MPI_Type_vector(nlen, 1, stride, MPI_DOUBLE, &type2);
	    MPI_Type_commit(&type2);

	    /* Run tests for this size information */
	    niter = BENV_NtestGetVal(options.nctx, nlen, 0);

	    if (options.progress && wrank == 0) {
		fprintf(stdout, "Manual pack/unpack, niter=%d\n", niter);
		fflush(stdout);
	    }
	    MPI_Barrier(MPI_COMM_WORLD);
	    /* User pack and unpack */

	    t0 = MPI_Wtime();
	    for (int m=0; m<niter; m++) {
		//if (options.progress && wrank == 0)
		//    fprintf(stdout, "Manual pack/unpack, iter=%d\n", m);
		if (wrank == rsend) {
		    ii = 0;
		    for (i=0; i<nlen; i++) {
			buf3[i] = buf1[ii];
			ii += stride;
		    }
		    //printf("sending to %d with tag %d\n", rrecv, m);
		    MPI_Send(buf3, nlen, MPI_DOUBLE, rrecv, m, comm);
		    MPI_Recv(buf3, nlen, MPI_DOUBLE, rrecv, m, comm,
			     MPI_STATUS_IGNORE);
		    ii = 0;
		    for (i=0; i<nlen; i++) {
			buf2[ii] = buf3[i];
			ii += stride;
		    }
		}
		else if (wrank == rrecv) {
		    //printf("receiving from %d with tag %d\n", rsend, m);
		    MPI_Recv(buf3, nlen, MPI_DOUBLE, rsend, m, comm,
			     MPI_STATUS_IGNORE);
		    ii = 0;
		    for (i=0; i<nlen; i++) {
			buf2[ii] = buf3[i];
			ii += stride;
		    }
		    ii = 0;
		    for (i=0; i<nlen; i++) {
			buf3[i] = buf1[ii];
			ii += stride;
		    }
		    MPI_Send(buf3, nlen, MPI_DOUBLE, rsend, m, comm);
		}
	    }
	    t0 = (MPI_Wtime() - t0) / niter;
	    BENV_TASetVal3(timing, 0, lidx, trial, t0);

	    if (options.progress && wrank == 0) {
		fprintf(stdout, "Vector type, niter=%d\n", niter);
		fflush(stdout);
	    }
	    MPI_Barrier(MPI_COMM_WORLD);
	    /* Vectype type */
	    t0 = MPI_Wtime();
	    for (int m=0; m<niter; m++) {
		if (wrank == rsend) {
		    MPI_Send(buf1, 1, type2, rrecv, m, comm);
		    MPI_Recv(buf2, 1, type2, rrecv, m, comm, MPI_STATUS_IGNORE);
		}
		else if (wrank == rrecv) {
		    MPI_Recv(buf2, 1, type2, rsend, m, comm, MPI_STATUS_IGNORE);
		    MPI_Send(buf1, 1, type2, rsend, m, comm);
		}
	    }
	    t0 = (MPI_Wtime() - t0) / niter;
	    BENV_TASetVal3(timing, 1, lidx, trial, t0);

	    if (options.progress && wrank == 0) {
		fprintf(stdout, "Resized type, niter=%d\n", niter);
		fflush(stdout);
	    }
	    MPI_Barrier(MPI_COMM_WORLD);
	    /* Resized type */
	    t0 = MPI_Wtime();
	    for (int m=0; m<niter; m++) {
		if (wrank == rsend) {
		    MPI_Send(buf1, nlen, type3, rrecv, m, comm);
		    MPI_Recv(buf2, nlen, type3, rrecv, m, comm,
			     MPI_STATUS_IGNORE);
		}
		else if (wrank == rrecv) {
		    MPI_Recv(buf2, nlen, type3, rsend, m, comm,
			     MPI_STATUS_IGNORE);
		    MPI_Send(buf1, nlen, type3, rsend, m, comm);
		}
	    }
	    t0 = (MPI_Wtime() - t0) / niter;
	    BENV_TASetVal3(timing, 2, lidx, trial, t0);

	    free(buf1);
	    free(buf2);
	    free(buf3);
	    buf1 = buf2 = buf3 = 0;
	    MPI_Type_free(&type2);
	    type2 = MPI_DATATYPE_NULL;
	}
    }
    MPI_Type_free(&type3);

    fp = stdout;
    if (options.outName && wrank == 0) {
	fp = fopen(options.outName, "w");
	if (!fp) {
	    fprintf(stderr, "Could not open %s for output\n",
		    options.outName);
	    fflush(stderr);
	    MPI_Abort(MPI_COMM_WORLD, 1);
	}
    }
    BENV_HwdescPrintAll(fp, MPI_COMM_NULL, hwc, 0);
    /* Timing output */
    if (wrank == 0) {
	const char *labels[] = {"User Pack/unpack", "Type Vector",
				"Type resized"};
	const char *datalabels[] = {"Pack", "Vector", "Resized" };
	BENV_TAEasyOutput(timing, options.taparms, fp,
			  options.outtime, options.outquartiles,
			  options.msgsizes, "MPI Datatype Performance",
			  "Size (doubles)", "Time (sec)", 1, 1,
			  labels, 0, "Doubles", datalabels);
	BENV_TAPlotFree(options.taparms);
    }
    if (options.outName && wrank == 0) fclose(fp);

    /* Free objects and data */
    //printf("About to free hwc and timing contexts\n");
    BENV_HwdescFreeCtx(hwc);
    BENV_TAFree(timing);
    MPI_Finalize();
    return 0;
}

/* ---------------------------------------------------------------------- */
int getOptions(int argc, char **argv, options_t *options)
{
    int i, rc;
    /* Set defaults */
    options->verbose       = 0;
    options->debug         = 0;
    options->progress      = 0;
    options->outName       = 0;
    options->nTrials       = 1;
    options->outtime       = 0;
    options->outquartiles  = 0;

    options->nctx = BENV_NtestInit(MPI_COMM_WORLD);

    options->nMsgSizes     = 0;
    options->msgsizes      = 0;
    options->stride        = 40;

    BENV_HwdescParmInit(&options->parms);
    options->taparms  = BENV_TAPlotInit();
    options->taparms->terminalname = strdup("pdf");

    for (i=1; i<argc; i++) {
	//printf("Processing arg %s\n", argv[i]);
	rc = BENV_NtestArg(argc, argv, &i, 0, options->nctx);
	BENV_ARGCHECK(rc,"error in ntest",return 1);
	rc = BENV_DebugArgCommon(argc, argv, &i);
	BENV_ARGCHECK(rc,"error in debug options", return 1);
	rc = BENV_HwdescArg(argc, argv, &i, "-hw", &options->parms);
	BENV_ARGCHECK(rc,"Error in hwdesc debug options", return 1);
	rc = BENV_TAPlotArg(argc, argv, &i, 0, options->taparms);
	BENV_ARGCHECK(rc,"error in taplot options",return 1);

	if      (strcmp(argv[i],"-v") == 0)  {
	    /* This allows multiple -v options to set higher levels of
	       debugging */
	    options->verbose++;
	}
	else if (strcmp(argv[i], "-d") == 0) options->debug = 1;
	else if (strcmp(argv[i], "-progress") == 0) options->progress = 1;
	else if (strcmp(argv[i], "-o") == 0) {
	    i++;
	    if (i < argc)
		options->outName = strdup(argv[i]);
	    else {
		fprintf(stderr, "-o missing value\n");
		fflush(stderr);
		return 1;
	    }
	}
	else if (strcmp(argv[i],"-pm") == 0) options->printMap = 1;
	else if (strcmp(argv[i],"-no-pm") == 0) options->printMap = 0;
	else if (strcmp(argv[i],"-pname") == 0) {
	    i++;
	    if (i < argc)
		options->mapName = strdup(argv[i]);
	    else {
		fprintf(stderr, "-pname missing value\n");
		fflush(stderr);
		return 1;
	    }
	}
	else if (strcmp(argv[i], "-sizes") == 0) {
	    i++;
	    if (i < argc) {
		options->msgsizes = BENV_RstringToArray(argv[i],
							&options->nMsgSizes);
	    }
	    else {
		fprintf(stderr, "-sizes missing value\n");
		fflush(stderr);
		return 1;
	    }
	}
	else if (strcmp(argv[i], "-ntrials") == 0) {
	    i++;
	    if (BENV_ArgGetint(i, argc, argv, &options->nTrials))
		return 1;
	}
	else if (strcmp(argv[i], "-stride") == 0) {
	    i++;
	    if (BENV_ArgGetint(i, argc, argv, &options->stride))
		return 1;
	}
	else if (strcmp(argv[i], "-tmin") == 0) {
	    options->outtime |= 0x1;
	}
	else if (strcmp(argv[i], "-tmax") == 0) {
	    options->outtime |= 0x2;
	}
	else if (strcmp(argv[i], "-tavg") == 0) {
	    options->outtime |= 0x4;
	}
	else if (strcmp(argv[i], "-quartiles") == 0) {
	    options->outquartiles = 1;
	}
	else if (strcmp(argv[i], "-help") == 0 ||
		 strcmp(argv[i], "-usage") == 0) {
	    printUsage();
	    return 1;
	}
	else {
	    fprintf(stderr, "Unrecognized option %s\n", argv[i]);
	    fflush(stderr);
	    return 1;
	}
    }
    /* Set the default if no option specified */
    if (options->outtime == 0) options->outtime = 0x1;

    return 0;
}

void printUsage(void)
{
fprintf(stderr, "dttest - Measure send/receive communication performance using MPI datatypes between two processes\n");

fprintf(stderr, "Command line arguments:\n");
fprintf(stderr, "\
 -sizes - Message sizes to use in testing. Can be a range, list, or arithmetic or geometric series\n\
 -stride n - Vector stride to use\n\
 -o fname - Output file name for performance data\n\
 -pm - Print the process map\n\
 -no-pm - Do not print process map\n\
 -pname fname - Print the map to file fname\n\
\n\
 -ntrials n - Number of times to repeat each test\n\
\n\
 -v - Turn on verbose messaging. Multiple '-v' options increase verbosity\n\
 -d - Turn on debugging output\n\
 -tmin - Output the minimum times measured\n\
 -tmax - Output the maximum times measured\n\
 -tavg - Output the average of all times measured\n\
 -quartiles - Output the quartiles for each of the tests\n\
 -progress - Show progress while running test\n");
    BENV_NtestArgPrintUsage(stderr, 0);
    BENV_HwdescArgPrintUsage(stderr, "-hw", -1);
    BENV_TAPlotArgPrintUsage(stderr, 0);
}
