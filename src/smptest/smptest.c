/*
 * Copyright (C) by University of Illinois 2025
 */
#include "benvconf.h"
#include "mpi.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _OPENMP
#include <omp.h>
#endif
#include "benvutil.h"
#include "benvmpiutil.h"
#include "ntest.h"
#include "hwdescnew.h"
#include "getsizes.h"
#include "benvdbg.h"
#include "arrindex.h"
#include "tarray.h"

CDBGDECL(SMPTEST);

/* FIXME: see baseenv/haloperf/nodecomm.c for some features not currently
   included here. These include:
   verbose - Provide more information. The verbose flag is recognized but
   no code takes advantage of it.
 */
/* OPTIONS_N_INTS is the number of integers in the options structure to
   broadcast to the other processes.  Make sure to update this define
   when any changes are made to the structure. Similar for the doubles */
#define OPTIONS_N_INTS 12
#define OPTIONS_N_DOUBLES 0
typedef struct {
    int verbose;     /* Provide more information about the operation of code */
    int debug;       /* Use an artificial mesh topology for debugging */
    int progress;    /* If true, show progress while running tests */
    int printMap;    /* Print the mapping of processes to the topology */
    int isThreaded;  /* Set if use multiple threads for communication */
    int isNonblocking; /* Set if use nonblocking communication */
    int nMsgSizes;   /* Number of message sizes provided */
    int nProcNum;    /* Number of elements in nprocarray */
    int nTrials;     /* Repeat the test this many times */
    int isOverlapped;/* Set if communication is overlapped with work */
    int overlapWork; /* Determines the amount of work */
    int outtime;     /* Determines which output data to provide. Bit mask */
    ntestctx_t *ntestctx;
    int *msgsizes;   /* Message sizes to use */
    int *nprocarray; /* Array of number of processes for tests */
    char *mapName;   /* Name for the mapping file. Only used on rank 0 */
    char *outName;   /* Name for output file.  If null, use stdout */
    hwdescParms parms;    /* Used to control how the hardware description is
			     determined */
    TAPlotInfo *taparms; /* For graphical output */
} options_t;

/* States for the communication call. */
typedef enum { IS_MASTER, IS_PARTNER, IS_IDLE } commstate_t;

/* Communication test routine */
typedef double (commroutine_t)(MPI_Comm, commstate_t st, int mrank, int prank,
			       int msgsize, int ntest, int *sbuf, int *rbuf);

/* Routine to add computation during communication (non-blocking
   communication only) */
void dowork(int len);
void doworkinit(int maxlen, int parm);

int getOptions(int argc, char *argv[], options_t *options);
int checkNodeDecomp(hwdescCtx *hwc);
int getPartners(hwdescCtx *hwc, int **masterranks, int **partnerranks,
		int *nranks);
int runTests(MPI_Comm comm, int nmsgsizes, const int msgsizes[],
	     int nranks, const int masterranks[], const int partnerranks[],
	     int nprocnum, const int nprocarray[],
	     commroutine_t *commroutine, double *timeArray,
	     TActx *timing, int trial, ntestctx_t *nctx);
double commBlockingSend(MPI_Comm comm, commstate_t st, int mrank, int prank,
			int len, int ntest, int *sbuf, int *rbuf);
double commNonblockingSend(MPI_Comm comm, commstate_t st, int mrank, int prank,
			   int len, int ntest, int *sbuf, int *rbuf);
#ifdef _OPENMP
double commBlockingSendThreaded(MPI_Comm comm, commstate_t st,
				int mrank, int prank,
				int len, int ntest, int *sbuf, int *rbuf);
#endif
void printUsage(void);

/* If true (see getOptions --progress), wrank==0 gives indication of progress */
static int showProgress = 0;

/*
 * This is an updated version of mpptest.
 *
 * It adds support for measuring performance between all processes on a
 * node, communicating with their counterparts on another node.
 *
 * It does not include many of the adaptive features of mpptest
 *
 * It uses the common timingarray and plot routines
 */

int main(int argc, char **argv)
{
    hwdescCtx *hwc=0;
    int      flag;
    int      rc, required, provided, wsize, wrank;
    int      *masterranks, *partnerranks, nranks;
    options_t options;
    double   *timeArray = 0;
//    int      tsize; /* Number of elements in a single block of timeArray */
    commroutine_t *commroutine = commBlockingSend;
    TActx    *timing;

    /* Create and initialize ntest count */
    options.ntestctx = BENV_NtestInit(MPI_COMM_NULL);

    options.taparms  = BENV_TAPlotInit();
    options.taparms->terminalname = strdup("pdf");
    /* Get command line information, including message size range */
    if (getOptions(argc, argv, &options)) {
	/* We can't use MPI_Abort until we call MPI_Init_thread */
	return 1;
    }

    if (options.isThreaded)
	required = MPI_THREAD_MULTIPLE;
    else
	required = MPI_THREAD_SINGLE;
    MPI_Init_thread(&argc, &argv, required, &provided);
    MPI_Comm_rank(MPI_COMM_WORLD, &wrank);
    MPI_Comm_size(MPI_COMM_WORLD, &wsize);

    if (options.isThreaded && provided != MPI_THREAD_MULTIPLE) {
	if (wrank == 0)
	    fprintf(stderr,
	    "MPI_THREAD_MULTIPLE not provided and required for thread tests\n");
	MPI_Abort(MPI_COMM_WORLD, 1);
    }

    /* In most MPI implementations, all processes will have the options.
       For best portability, rank 0 should broadcast the values to all
       of the others. However, this is awkward for the structures (such
       a hwdescCtx), so we will assume that all processes, even before
       calling MPI_Init_thread, have all of the command line options */
    /* Get the msg sizes if defined as an array of values */
    if (options.nMsgSizes == 0) {
	/* Create the array of values from 1 to 32*1024 by powers of 2 */
	options.msgsizes = BENV_GetSizesMult(1, 32*1024, 2.0,
					     &options.nMsgSizes);
    }

    /* Complete the initialization of the ntest routines */
    BENV_NtestInitPostMPIInit(options.ntestctx, MPI_COMM_WORLD);
    BENV_NtestInitInfo(options.ntestctx, options.nMsgSizes);

    /* nprocarray set after getPartners */
    /* Set debugging options */
    BENV_DebugPostMPIInit();
    if (options.progress && wrank == 0) showProgress = 1;

    /* Pick alternate test routines if requested */
    if (options.isNonblocking)
	commroutine = commNonblockingSend;
#ifdef _OPENMP
    else if (options.isThreaded)
	commroutine = commBlockingSendThreaded;
#endif

    CDBG(SMPTEST,BASIC,"Done with options");

    /* Get information on the nodes and processes, so that we can
       determine the communication partners */
    /* First set any debugging options */
    /* Set objs for a default of 2 nodes */
    options.parms.nobjs[0] = 2;
    options.parms.nobjs[1] = 1;
    options.parms.nobjs[2] = 1;
    options.parms.nnobj    = 3;
    options.parms.policy   = 0;
    flag = BENV_HWDESC_USE_ALL;
    if (options.debug) {
	flag = BENV_HWDESC_USE_DEBUG;
    }
    if (options.verbose)
	BENV_HwdescCvarSet("debug", 1);
    BENV_HwdescCvarInit();
    rc = BENV_HwdescGetDescGeneral(MPI_COMM_WORLD, flag, &options.parms, &hwc);

    CDBGV(SMPTEST,BASIC,"Done with GetDescGeneral (depth = %d)\n", hwc->nlevel);

    /* Sanity check that we have a usable decomposition */
    BENV_HwdescPrintAll(stdout, hwc->collinfo[0].objcomm, hwc, 0);
    if (wrank == 0) {
	BENV_HwdescPrintLocal(stdout, hwc, "wrank=0 hwc:");
    }
    rc = checkNodeDecomp(hwc);
    if (rc) {
	if (wrank == 0) {
	    fprintf(stderr, "Failed check for node decomposition!\n");
	    fflush(stderr);
	}
	MPI_Abort(MPI_COMM_WORLD, 2);
    }

    /* Determine the communication partners */
    rc = getPartners(hwc, &masterranks, &partnerranks, &nranks);

    /* Check that nprocnum and nprocarray is consistent. If nprocnum
     was not set, set it here. */
    /* Get the number of processes to use for the tests */
    if (options.nProcNum > 0) {
	/* Validate values: in range and monotone increasing */
	if (wrank == 0) {
	    int prevval = -1;
	    for (int i=0; i<options.nProcNum; i++) {
		int curval = options.nprocarray[i];
		if (curval < 1 || curval > nranks) {
		    fprintf(stderr, "Invalid nprocs value[%d]=%d\n",
			    i, options.nprocarray[i]);
		    MPI_Abort(MPI_COMM_WORLD, 3);
		}
		if (curval <= prevval) {
		    fprintf(stderr, "Nonmonotone nprocs values %d <= %d\n",
			    curval, prevval);
		    MPI_Abort(MPI_COMM_WORLD, 4);
		}
		prevval = curval;
	    }
	}
	/* Values are valid; ensure all processes have them. */
	MPI_Bcast(options.nprocarray, options.nProcNum, MPI_INT,
		  0, MPI_COMM_WORLD);
    }
    else {
	/* Create the array of values from 1 to the number of processes
	   selected */
	options.nprocarray = BENV_GetSizesArith(1, nranks, 1,
						&options.nProcNum);
    }


    CDBGV(SMPTEST,BASIC,"Done with getPartners (nranks = %d)\n", nranks);
    /* Create the TA for the timing results */
    timing = BENV_TAInit3(options.nProcNum, options.nMsgSizes, options.nTrials);

    /* Perform the tests, saving the timing data.
       Includes option to run tests multiple times, not just as an average
       over runs at a give size.
       Pass the function used to perform the communication. The outer framework
       is the same. On the process with rank 0 in hw[0].comm, fills in
       timerArray (nranks x nMsgSizes array of doubles) with the time
       returned by commroutine.
    */
    if (options.isOverlapped) {
	int maxlen = 0, i;
	for (i=0; i<options.nMsgSizes; i++) {
	    if (maxlen < options.msgsizes[i]) maxlen = options.msgsizes[i];
	}
	doworkinit(maxlen, options.overlapWork);
    }
    for (int trial=0; trial<options.nTrials; trial++) {
	CDBGV(SMPTEST,BASIC,"Running tests for trial %d\n", trial);
	if (showProgress) fprintf(stdout, "Trial %d\n", trial);
	rc = runTests(hwc->collinfo[0].objcomm,
		      options.nMsgSizes, options.msgsizes,
		      nranks, masterranks, partnerranks,
		      options.nProcNum, options.nprocarray,
		      commroutine,
		      0/*timeArray+trial*tsize*/, timing, trial, options.ntestctx);
    }
    CDBG(SMPTEST,BASIC,"Tests completed");

    /* Generate report */
    {
    FILE *fp;
    double *tarray=0;
    if (wrank == 0) {
	if (options.outName) {
	    fp = fopen(options.outName, "w");
	    if (!fp) {
		fprintf(stderr, "Could not open %s for output\n",
			options.outName);
		MPI_Abort(MPI_COMM_WORLD, 6);
	    }
	}
	else fp = stdout;
    }
    if (options.printMap) {
	FILE *fm = fp;
	if (options.mapName) {
	    fm = fopen(options.mapName, "w");
	}
	BENV_HwdescPrintAll(fm, hwc->collinfo[0].objcomm, hwc, 0);
	CDBG(SMPTEST,BASIC,"Output Hwdesc map");
	if (options.mapName) {
	    fclose(fm);
	}
    }

    if (wrank == 0) {
	int si[3], ei[3];
	double *dvals;
	int    nr;
	si[0] = 0;
	si[1] = 0;
	si[2] = 0;
	ei[0] = options.nProcNum-1;
	ei[1] = options.nMsgSizes-1;
	ei[2] = options.nTrials-1;
	dvals = (double *) malloc((ei[0]-si[0]+1)*(ei[1]-si[1]+1)*sizeof(double));
	if (!dvals) {
	    fprintf(stderr, "Unable to allocated dvals!\n"); fflush(stderr);
	    MPI_Abort(MPI_COMM_WORLD, 7);
	}
	/* FIXME: Add MIN/MAX/AVG as requested in options.
	   Add option to print candlestick data for each # of processes,
	   in a way that gnuplot will handle for a candlestick plot */

	BENV_TAExtractData(timing, BENV_TA_MIN, si, ei, dvals);
	/* Print the column headings */
	/* FIXME: Make this a printheading routine */
	fprintf(fp, "\nInts");
	for (nr=0; nr<options.nProcNum; nr++)
	    fprintf(fp, "\t%-8d", options.nprocarray[nr]);
	fprintf(fp, "\n");
	/* Print the data */
	BENV_UtilPrintDouble2D(fp, ei[1]-si[1]+1, ei[0]-si[0]+1, "%.2e\t",
			       1, options.msgsizes, dvals);
	free(dvals);

	/* Working code to plot each process pair with candlestick data */
	/* Generate the quartile data and output */
	if (options.taparms->rootname ||
	    (options.taparms->datafname && options.taparms->cmdfname)) {
	    /* Duplidate the above with easy output */
	    BENV_TAEasyOutput(timing, options.taparms, fp,
			      options.outtime, 1 /* always do quartiles */,
			      options.msgsizes, "Concurrent pingpong",
			      "Size (ints)", "Time (sec)", 1, 1,
			      0, options.nprocarray, "Ints", 0);
	    BENV_TAPlotFree(options.taparms);
	}

	if (options.ntestctx->ntestinfo) {
	    fprintf(fp, "\nInformation on the selection of ntest used in these tests\n");
	    BENV_NtestPrintInfo(fp, options.ntestctx, options.nMsgSizes,
				options.msgsizes);
	}
	if (options.outName) fclose(fp);

    }
    if (tarray) free(tarray);
    }
    /* Cleanup and free */
    BENV_TAFree(timing);
    free(timeArray);
    free(masterranks);
    free(partnerranks);

    MPI_Finalize();
    return 0;
}

/* ------------------------------------------------------------------------ */
int getOptions(int argc, char *argv[], options_t *options)
{
    int i;
    /* Set defaults */
    /* FIXME: Set ntest defaults here */
    options->verbose       = 0;
    options->debug         = 0;
    options->progress      = 0;
    options->printMap      = 0;
    options->isThreaded    = 0;
    options->isNonblocking = 0;
    options->isOverlapped  = 0;
    options->overlapWork   = 10; /* Default value */
    options->nTrials       = 1;
    options->outtime       = 0; /* Use tmin */
    options->mapName       = 0;
    options->outName       = 0;
    options->nMsgSizes     = 0;
    options->msgsizes      = 0;
    options->nProcNum      = 0;
    BENV_HwdescParmInit(&options->parms);

    for (i=1; i<argc; i++) {
	//printf("Processing arg %s\n", argv[i]);
	int rc;
	/* First, check for other options */
	rc = BENV_NtestArg(argc, argv, &i, 0, options->ntestctx);
	BENV_ARGCHECK(rc,"error in ntest options",return 1);
	rc = BENV_HwdescArg(argc, argv, &i, "-hw", &options->parms);
	BENV_ARGCHECK(rc,"error in hwdesc options",return 1);
	rc = BENV_TAPlotArg(argc, argv, &i, 0, options->taparms);
	BENV_ARGCHECK(rc,"error in taplot options",return 1);

	if      (strcmp(argv[i],"-v") == 0)  {
	    /* This allows multiple -v options to set higher levels of
	       debugging */
	    options->verbose++;
	}
	else if (strcmp(argv[i], "-d") == 0) options->debug = 1;
	else if (strcmp(argv[i], "-progress") == 0) options->progress = 1;
#ifdef _OPENMP
	else if (strcmp(argv[i], "-t") == 0) options->isThreaded = 1;
#endif
	else if (strcmp(argv[i], "-nb") == 0) options->isNonblocking = 1;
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
	else if (strcmp(argv[i], "-nprocs") == 0) {
	    i++;
	    if (i < argc) {
		options->nprocarray = BENV_RstringToArray(argv[i],
							  &options->nProcNum);
	    }
	    else {
		fprintf(stderr, "-nprocs missing value\n");
		fflush(stderr);
		return 1;
	    }
	}
	else if (strcmp(argv[i], "-olap") == 0) {
	    options->isOverlapped  = 1;
	}
	else if (strcmp(argv[i], "-olapsize") == 0) {
	    i++;
	    if (BENV_ArgGetint(i, argc, argv, &options->overlapWork))
		return 1;
	}
	else if (strcmp(argv[i], "-ntrials") == 0) {
	    i++;
	    if (BENV_ArgGetint(i, argc, argv, &options->nTrials))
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

/*
 * TODO: Add a way to run on a subset of nranks partners - note that
 * we still need the full set of partners, so that we can run with
 * that many partners.  But rather than, for example, running with 1,
 * 2, ... 128 concurrently communication processes, we'd like to have
 * the option to run with 1..16,18,20,..,32, 36, 40, .. 64, 80, 96,
 * .. 128 (eg, number of partners is 1:16,18:2:32,36:4:64,80:16:128)
 *
 * Input Parameters:
 */
int runTests(MPI_Comm comm, int nmsgsizes, const int msgsizes[],
	     int nranks, const int masterranks[], const int partnerranks[],
	     int nprocnum, const int nprocarray[],
	     commroutine_t *commroutine, double *timeArray,
	     TActx *timing, int trial,
	     ntestctx_t *nctx)
{
    commstate_t state;
    int lrank, i, lidx, len, mrank, prank, nr, maxsize, ntest;
    int *sbuf, *rbuf;
    double t;
    int curprocnumidx;

    MPI_Comm_rank(comm, &lrank);

    maxsize = msgsizes[nmsgsizes-1];
    sbuf = (int *)malloc(maxsize * sizeof(int));
    rbuf = (int *)malloc(maxsize * sizeof(int));
    for (i=0; i<maxsize; i++) {
	sbuf[i] = i;
	rbuf[i] = -i;
    }

    if (showProgress) {
	fputs("\tsize:", stdout);
	fflush(stdout);
    }
    for (lidx=0; lidx<nmsgsizes; lidx++) {
	len   = msgsizes[lidx];
	if (showProgress) {
	    fprintf(stdout,"%d,", len);
	    fflush(stdout);
	}
	/* Move ntestGetVal into nr loop if ntestGetVal used nc */
	ntest = BENV_NtestGetVal(nctx, len, 1 /* ?? 0 */);
	state = IS_IDLE;
	curprocnumidx = 0;
	CDBGV(SMPTEST,BASIC,"About to run test %d with ntest=%d\n", i, ntest);
	for (nr=0; nr<nranks; nr++) {
	    /* Once a process becomes active, it stays active for this
	       message size */
	    if (state == IS_IDLE) {
		/* are we a master or partner or still idle? */
		if (lrank == masterranks[nr]) {
		    state = IS_MASTER;
		    mrank = lrank;
		    prank = partnerranks[nr];
		}
		else if (lrank == partnerranks[nr]) {
		    state = IS_PARTNER;
		    mrank = masterranks[nr];
		    prank = lrank;
		}
	    }

	    /* Only run the tests if the number of ranks is the current
	       value in nprocarray */
	    if (nr + 1 == nprocarray[curprocnumidx]) {
		double t0;
		if (nr == 0) t = MPI_Wtime();
		/*timeArray[idx2(lidx,curprocnumidx,nmsgsizes,nprocnum)] = */
		t0 = (*commroutine)(comm, state, mrank, prank, len, ntest,
				    sbuf, rbuf);
		BENV_TASetVal3(timing,curprocnumidx,lidx,trial, t0);
		/* For the first test (2 processes), record the ntest and
		   the actual time for the test */
		if (nr == 0) {
		    t0 = MPI_Wtime() - t;
		    BENV_NtestSaveInfo(nctx, lidx, ntest, t0);
		}
		curprocnumidx++;
	    }

	}
	CDBGV(SMPTEST,BASIC,"Done running test %d\n",lidx);
    }
    if (showProgress) {
	fputc('\n', stdout);
	fflush(stdout);
    }
    free(rbuf);
    free(sbuf);
    return 0;
}

/*
 * Sanity check on the decomposition. Return 0 on success, non-zero on
 * failure. Rank 0 in the hw[0].comm communicator prints messages to
 * stderr.
 *
 * Consider making a BENV_ version that also tests for consistency
 */
int checkNodeDecomp(hwdescCtx *hwc)
{
    int nodelevel, isexact, rc, wrank, nsize;
    MPI_Comm comm;

    MPI_Comm_rank(hwc->collinfo[0].objcomm, &wrank);
    /* Things to check:
       2 distinct comms at level 1 (level 0 is MPI_COMM_WORLD)
       Both comms have the same size.
       ToDo: if depth > 2 and we take into account the lower levels,
       we will need to check them as well
    */
    if (hwc->nlevel < 2) {
	if (wrank == 0) {
	    fprintf(stderr, "hwdepth = %d; need at least 2\n", hwc->nlevel);
	    fflush(stderr);
	}
	return 1;
    }
    /* Find the NODE level */
    comm = hwc->collinfo[0].objcomm;
    BENV_HwdescFindObject(hwc, BENV_HWDESC_NODE, &nodelevel, &isexact);
    rc = BENV_CheckSameInts(comm, &isexact, 1);
    if (rc != 0) {
	if (wrank == 0) {
	    fprintf(stderr, "Not all processes have a Node object!\n");
	    fflush(stderr);
	}
	return 1;
    }
    if (!isexact) {
	if (wrank == 0) {
	    fprintf(stderr, "No NODE object in the hwdesc description!\n");
	    fflush(stderr);
	}
	return 1;
    }
    if (nodelevel == 0) {
	if (wrank == 0) {
	    fprintf(stderr, "There must be a parent level to the node\n");
	    fflush(stderr);
	}
	return 1;
    }

    /* Check that we have exactly two nodes */
    if (hwc->collinfo[nodelevel].nSiblings != 2) {
	if (wrank == 0) {
	    fprintf(stderr, "Expected 2 nodes, found %d %s\n",
		    hwc->collinfo[nodelevel].nSiblings,
		    BENV_HwdescKindStr(hwc->objinfo[nodelevel].kind));
	    fflush(stderr);
	}
	return 1;
    }

    /* Check that each node has the same number of processes. Because there
       are only two nodes, we could just compare the number on the current
       node with the total, but we'll use the check-same routine to allow
       easy generalization to more nodes */
    MPI_Comm_size(hwc->collinfo[nodelevel].objcomm, &nsize);
    rc = BENV_CheckSameInts(comm, &nsize, 1);
    if (rc != 0) {
	if (wrank == 0) {
	    fprintf(stderr, "Different number of processes on each node\n");
	    fflush(stderr);
	}
	/* Could collect size from the leaders to have more detailed output */
	return 1;
    }

    return 0;
}

/*
 * Get the ranks in hw[0].comm of the master (node 0) and partner (node 1)
 * processes. Assumes a correct decomposition (see checkNodeDecomp)
 *
 * UPDATE: If hwdepth >= 3, i.e., there is another non-trivial level
 * within the node, order partners to round-robin distribute ranks. E.g.,
 * if there are multiple sockets, distribute amongst the sockets
 */
int getPartners(hwdescCtx *hwc,
		int **masterranks, int **partnerranks, int *nranks)
{
    int       nrank, nsize, *mranks, *pranks, nodelevel, isexact;

    BENV_HwdescFindObject(hwc, BENV_HWDESC_NODE, &nodelevel, &isexact);
    /* CheckNodeDecomp already confirmed a consistent description of the
       hardware */

    /* The leader processes in each comm will determine the ranks in
       hw[0].comm of the processes in the respective comm. These are then
       broadcast to *all* processes in hw[0].comm. */
    MPI_Comm_rank(hwc->collinfo[nodelevel].objcomm, &nrank);   /* nrank is rank-in-node */
    MPI_Comm_size(hwc->collinfo[nodelevel].objcomm, &nsize);
    mranks = (int *)malloc(nsize*sizeof(int));
    pranks = (int *)malloc(nsize*sizeof(int));
    if (!mranks || !pranks) {
	fprintf(stderr, "Unable to allocate %d words for ranks\n", 2*nsize);
	fflush(stderr);
	MPI_Abort(hwc->collinfo[0].objcomm, 8);
    }
    /* Are we a local leader? */
    if (nrank == 0) {
	MPI_Group pgroup, ngroup;
	int *ranks, *allranks;
	allranks = (int *)malloc(nsize*sizeof(int));
	if (!allranks) {
	    fprintf(stderr, "Unable to allocate %d words for ranks\n", nsize);
	    fflush(stderr);
	    MPI_Abort(hwc->collinfo[0].objcomm, 9);
	}
	if (/*hwc->objinfo[1].objidx*/
	    hwc->collinfo[nodelevel].siblingNum == 0) ranks = mranks;
	else                ranks = pranks;
	for (int i=0; i<nsize; i++) allranks[i] = i;
	MPI_Comm_group(hwc->collinfo[nodelevel-1].objcomm, &pgroup);
	MPI_Comm_group(hwc->collinfo[nodelevel].objcomm, &ngroup);
	MPI_Group_translate_ranks(ngroup, nsize, allranks, pgroup, ranks);
	MPI_Group_free(&ngroup);
	MPI_Group_free(&pgroup);
	free(allranks);
    }
    /* Broadcast the ranks */
    /* leaders[0] is node 0, leaders[1] is node 1 */
    MPI_Bcast(mranks, nsize, MPI_INT, hwc->collinfo[1].leadersInParent[0],
	      hwc->collinfo[0].objcomm);
    MPI_Bcast(pranks, nsize, MPI_INT, hwc->collinfo[1].leadersInParent[1],
	      hwc->collinfo[0].objcomm);

    *masterranks  = mranks;
    *partnerranks = pranks;
    *nranks       = nsize;

    return 0;
}

/* Communication timing routines
 */
double commBlockingSend(MPI_Comm comm, commstate_t st, int mrank, int prank,
			int len, int ntest, int *sbuf, int *rbuf)
{
    double t = -1.0;
    int k, tag = 1 + ntest;

    MPI_Barrier(comm);
    if (st == IS_MASTER) {
	t = MPI_Wtime();
	for (k=0; k<ntest; k++) {
	    MPI_Send(sbuf,len,MPI_INT,prank,tag+k,comm);
	    MPI_Recv(rbuf,len,MPI_INT,prank,tag+k,comm, MPI_STATUS_IGNORE);
	}
	t = (MPI_Wtime() - t)/ntest;
    }
    else if (st == IS_PARTNER) {
	t = MPI_Wtime();
	for (k=0; k<ntest; k++) {
	    MPI_Recv(rbuf,len,MPI_INT,mrank,tag+k, comm, MPI_STATUS_IGNORE);
	    MPI_Send(sbuf,len,MPI_INT,mrank,tag+k, comm);
	}
	t = (MPI_Wtime() - t)/ntest;
    }
    /* else state is IS_IDLE; ignore */
    MPI_Allreduce(MPI_IN_PLACE, &t, 1, MPI_DOUBLE, MPI_MAX, comm);
    return t;
}

double commNonblockingSend(MPI_Comm comm, commstate_t st, int mrank, int prank,
			   int len, int ntest, int *sbuf, int *rbuf)
{
    double t = -1.0;
    int k, tag = 1 + ntest;
    MPI_Request req[2];

    MPI_Barrier(comm);
    if (st == IS_MASTER) {
	t = MPI_Wtime();
	for (k=0; k<ntest; k++) {
	    MPI_Isend(sbuf,len,MPI_INT,prank,tag+k,comm, &req[0]);
	    MPI_Irecv(rbuf,len,MPI_INT,prank,tag+k,comm, &req[1]);
	    dowork(len);
	    MPI_Waitall(2, req, MPI_STATUSES_IGNORE);
	}
	t = (MPI_Wtime() - t)/ntest;
    }
    else if (st == IS_PARTNER) {
	t = MPI_Wtime();
	for (k=0; k<ntest; k++) {
	    MPI_Irecv(rbuf,len,MPI_INT,mrank,tag+k, comm, &req[0]);
	    MPI_Isend(sbuf,len,MPI_INT,mrank,tag+k, comm, &req[1]);
	    dowork(len);
	    MPI_Waitall(2, req, MPI_STATUSES_IGNORE);
	}
	t = (MPI_Wtime() - t)/ntest;
    }
    /* else state is IS_IDLE; ignore */

    MPI_Allreduce(MPI_IN_PLACE, &t, 1, MPI_DOUBLE, MPI_MAX, comm);
    return t;
}

#ifdef _OPENMP
double commBlockingSendThreaded(MPI_Comm comm, commstate_t st,
				int mrank, int prank,
				int len, int ntest, int *sbuf, int *rbuf)
{
    double t = -1.0;

#pragma omp parallel
    {
    int i, k;
    int tid=omp_get_thread_num();
    int tag = 1 + ntest +  tid*128;
    /* Reallocated the buffers so that there are per-thread buffers;
       Also touch them so that "first touch" has already happened */
    int *stbuf, *rtbuf;
    stbuf = (int *)malloc(len * sizeof(int));
    rtbuf = (int *)malloc(len * sizeof(int));

    for (i=0; i<len; i++) {
        stbuf[i] = i;
        rtbuf[i] = -i;
    }

#pragma omp master
    MPI_Barrier(comm);
#pragma omp barrier
    if (st == IS_MASTER) {
#pragma omp master
	t = MPI_Wtime();
	for (k=0; k<ntest; k++) {
	    MPI_Send(stbuf,len,MPI_INT,prank,tag+k,comm);
	    MPI_Recv(rtbuf,len,MPI_INT,prank,tag+k,comm, MPI_STATUS_IGNORE);
	}
#pragma omp barrier
#pragma omp master
	t = (MPI_Wtime() - t)/ntest;
    }
    else if (st == IS_PARTNER) {
#pragma omp master
	t = MPI_Wtime();
	for (k=0; k<ntest; k++) {
	    MPI_Recv(rtbuf,len,MPI_INT,mrank,tag+k, comm, MPI_STATUS_IGNORE);
	    MPI_Send(stbuf,len,MPI_INT,mrank,tag+k, comm);
	}
#pragma omp barrier
#pragma omp master
	t = (MPI_Wtime() - t)/ntest;
    }
    free(stbuf);
    free(rtbuf);
    } /* omp parallel */
    /* else state is IS_IDLE; ignore */
    MPI_Allreduce(MPI_IN_PLACE, &t, 1, MPI_DOUBLE, MPI_MAX, comm);
    return t;
}
#endif

/* */
static double *workarray=0;
static int workarraymaxlen=0;
static int workparm = 10;
void doworkinit(int maxlen, int parm)
{
    if (!workarray || workarraymaxlen < maxlen*parm) {
	if (workarray) free(workarray);
	workarray = (double *)malloc(maxlen * parm * sizeof(double));
	if (!workarray) {
	    fprintf(stderr, "Unable to allocate %d doubles\n", maxlen);
	    fflush(stderr);
	    MPI_Abort(MPI_COMM_WORLD, 10);
	}
	workarraymaxlen = maxlen;
    }
    workparm        = parm;

}
/* dowork is always called in the nonblocking case; if -olap has *not* been
   selected, this routine will return immediately */
void dowork(int len)
{
    int i, totlen = len*workparm;
    if (!workarray) return;
    for (i=0; i<totlen; i++) workarray[i] += 1.0e-6;
}
/* */

/*D
  smptest - Measure send/receive communication performance between multicore
            nodes

Arguments:
+ -sizes - Message sizes to use in testing. Can be a range, list, or arithmetic
 or geometric series
. -nprocs - Number of processes to use. Can be a range, list, or arithmetic or
 geometric series

. -t - Run communication in all available OpenMP threads. Only available if
  OpenMP is available (otherwise, '-t' is not a valid argument)
. -nb - Use nonblocking rather than blocking communication
. -o fname - Output file name for performance data
. -pm - Print the process map (print map means??)
. -no\-pm - Do not print process map
. -pname fname - Print the map to file fname

. -olap - Test communication/computation overlap with a work array whose
 size is proportional to the message length
. -olapsize n - Work size is 'n' time message length for computation

. -ntrials n - Number of times to repeat each test
. -v - Turn on verbose messaging. Multiple '-v' options increase verbosity
. -d - Turn on debugging output
- -progress - Show progress while running test

.N ntestoptions
.N taplotoptions
.N hwdescoptions

Reference:
 An earlier version of this program was developed to explore the impact of
 having multiple threads or processes communicating at the same time between
 nodes, rather than a single process on each node.

 Modeling MPI Communication Performance on SMP Nodes: Is it Time to Retire
 the Ping Pong Test
 William Gropp, Luke N. Olson, and Philipp Samfass
 EuroMPI '16: Proceedings of the 23rd European MPI Users' Group Meeting,
 September 2016, Pages 41–50
 https://dl.acm.org/doi/10.1145/2966884.2966919
D*/

void printUsage(void)
{
    fprintf(stderr, "smptest - Measure send/receive communication performance between multicore nodes\n");

    fprintf(stderr, "Command line arguments:\n");
    fprintf(stderr, "\
 -sizes - Message sizes to use in testing. Can be a range, list, or arithmetic or geometric series\n\
 -nprocs - Number of processes to use. Can be a range, list, or arithmetic or geometric series\n\
\n\
 -t - Run communication in all available OpenMP threads. Only available if\n\
  OpenMP is available (otherwise, '-t' is not a valid argument)\n\
 -nb - Use nonblocking rather than blocking communication\n\
 -o fname - Output file name for performance data\n\
 -pm - Print the process map\n\
 -no-pm - Do not print process map\n\
 -pname fname - Print the map to file fname\n\
\n\
 -olap - Test communication/computation overlap with a work array whose\n\
 size is proportional to the message length\n\
 -olapsize n - Work size is 'n' time message length for computation\n\
 -ntrials n - Number of times to repeat each test\n\
\n\
 The options -tmin, -tmax, and -tavg may be used in combination, generating\n\
 output for each of the choices.\n\
 -tmin - Output the minimum of the times for each test (of the ntest trials)\n\
 -tmax - Output the maximum of the times for each test\n\
 -tavg - Output the average of the times for each test\n\
 -v - Turn on verbose messaging. Multiple '-v' options increase verbosity\n\
 -d - Turn on debugging output\n\
 -progress - Show progress while running test\n");

    BENV_NtestArgPrintUsage(stderr, "");
    BENV_HwdescArgPrintUsage(stderr, "-hw", -1);
    BENV_TAPlotArgPrintUsage(stderr, "");
}
