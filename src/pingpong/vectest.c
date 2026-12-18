/* */

#include "benvconf.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mpi.h"
#include "benvutil.h"
#include "ntest.h"
#include "tarray.h"
#include "benvmem.h"
#include "hwdescnew.h"
#include "pingtst.h"

typedef struct {
    int verbose;     /* Provide more information about the operation of code */
    int progress;    /* If true, show progress while running tests */
//    int printMap;    /* Print the mapping of processes to the topology */
    int printNtest;
    int nMsgSizes;   /* Number of message sizes provided */
    int nTrials;     /* Repeat the test this many times */
    int stride;      /* Stride for vector type */
    int checkData;   /* If true, check that data is communicated correctly */
    int checkOnHost; /* If true, copy data from device to host and check there */
    int checksync;   /* value 1 if serialize check to improve readability of
			output */
    MemObj_type mtype; /* Memory type (e.g., malloc on CPU or GPU) */
    ntestctx_t *ntestctx;
    hwdescParms hwparms; /* Parameters for hwdesc creation */
    int *msgsizes;   /* Message sizes to use */
    const char *outName;   /* Name for output file.  If null, use stdout */
    const char *outRawName; /* Name for output of raw date. If null, no output */
//    const char *mapname;   /* Name for output of process map */
    TAPlotInfo *taparms;
} options_t;

int getOptions(int argc, char **argv, options_t *options);
void printUsage(void);

/* Working file for example code that performs pingpong communication
   that might use memory in annother device (accelerator)
*/
/*D vectest - A simple pingpong communication test with strided data that can
 use GPU memory

Command line options:
+ -sizes - Message sizes to use in testing. Can be a range, list, or arithmetic
 or geometric series
. -stride n - Stride for the vector type (number of doubles between successive
 entries
. -ntrials n - Number of times to repeat each test
. -v - Turn on verbose messaging. Multiple '-v' options increase verbosity
. -progress - Show progress while running test
. -check - Check that the data is correctly received
. -checkonhost - Move data from device to host and then check that the data
                has been correctly received
. -checksync - serialize the checks to improve readability of the output
. -o filename - Send output to the named file
. -oraw filename - Send the raw data to the named file
- -help or -usage - Print this information and exit

.N ntestoptions
.N taplotoptions
.N hwdescoptions
.N memoptions

Notes:
See 'pingpong' for a version that uses contiguous data.

This uses an MPI resized datatype, not a datatype from 'MPI_Type_vector'.
  D*/
int main(int argc, char **argv)
{
    int provided, wrank, srcrank, destrank;
    size_t maxlenbytes;
    options_t options;
    MemObj_t *mosend, *morecv;
    TActx *ta;
    hwdescCtx *hwc;
    MPI_Datatype vectype;

    /* Initialize MPI */
    MPI_Init_thread(&argc, &argv, MPI_THREAD_FUNNELED, &provided);
    MPI_Comm_rank(MPI_COMM_WORLD, &wrank);

    /* Create and initialize ntest count */
    options.ntestctx = BENV_NtestInit(MPI_COMM_WORLD);

    /* Set default hwparms */
    options.hwparms.policy   = 0;
    options.hwparms.nnobj    = 1;
    options.hwparms.nobjs[0] = 2;
    options.hwparms.printMap = 0;

    /* Process command line */
    getOptions(argc, argv, &options);

    BENV_NtestInitInfo(options.ntestctx, options.nMsgSizes);

    /* Create variable resized datatype */
    MPI_Type_create_resized(MPI_DOUBLE, 0, options.stride*sizeof(double),
			    &vectype);
    MPI_Type_commit(&vectype);

    /* TODO: Need options for: recv with type as well as send (will need
       a different check routine); MPI_Type_vector as an option (but a
       separate type for each msglen) */

    /* Determine active processes and get hw info */
    srcrank  = 0;
    destrank = 1;
    if (options.hwparms.printMap) {
	int flag = BENV_HWDESC_USE_ALL;
	int rc;
        FILE *mfp;
	if (options.verbose)
	    BENV_HwdescCvarSet("debug", 1);
	BENV_HwdescCvarInit();
	rc = BENV_HwdescGetDescGeneral(MPI_COMM_WORLD, flag, &options.hwparms,
				       &hwc);
	mfp = fopen(options.hwparms.mapname, "w");
	BENV_HwdescPrintAll(mfp, hwc->collinfo[0].objcomm, hwc, 0);
	fclose(mfp);
	/* FIXME: where do we free hwc? */
    }

    /* Any device initialization for the given memory type */
    BENV_MemDeviceInit(options.mtype);

    /* Create and initialize timing data */
    ta = BENV_TAInit3(1, options.nMsgSizes, options.nTrials);

    /* Allocate largest memory objects (send and recv) */
    maxlenbytes = options.msgsizes[options.nMsgSizes-1] * sizeof(double);
    /* Send buffer is maxlenbytes * stride */
    mosend = BENV_MemAlloc(maxlenbytes*options.stride, options.mtype);
    morecv = BENV_MemAlloc(maxlenbytes, options.mtype);

    /* Iterate over tests, message sizes (? which order?), recording
       timing data. Note distribute tests with the same message length
       in time to get better average, e.g., avoid sampling during the same
       disturbance */
    /* By starting trials at -1 and only recording timing starting with
       trial 0, we include a startup run. In practice (on some systems),
       the first run (trial -1) takes significantly longer than the
       subsequent runs */
    for (int trial=-1; trial<options.nTrials; trial++) {
	if (options.progress) fprintf(stdout, "Trial %d\n", trial);
	for (int lidx=0; lidx<options.nMsgSizes; lidx++) {
	    long msglen;
	    int  ntest;
	    double t0;
	    msglen = options.msgsizes[lidx];
	    /* Determine the number of times to run this test */
	    ntest = BENV_NtestGetVal(options.ntestctx, msglen, 0);
	    /* Initialize data starting with rank*msglen */
	    BENV_MemInitValue1D(mosend, 2*msglen*options.stride,
				wrank*msglen*options.stride,
				0, msglen*options.stride, 0.0, 1.0);
	    /* Init the receive buffer so we can spot unset entries */
	    BENV_MemInitValue1D(morecv, 2*msglen, wrank*msglen, 0, msglen,
				-1.0, -1.0);
#if 0
	    if (wrank == 1) {
		fprintf(stdout, "Send buffer init as: ");
		printDoubleArray(stdout, mosend->memptr, msglen*options.stride);
	    }
#endif

	    MPI_Barrier(MPI_COMM_WORLD);
	    t0 = MPI_Wtime();
	    for (int iter=0; iter<ntest; iter++) {
		if (wrank == srcrank) {
		    MPI_Send(mosend->memptr, msglen, vectype, destrank, iter,
			     MPI_COMM_WORLD);
		    MPI_Recv(morecv->memptr, msglen, MPI_DOUBLE, destrank, iter,
			     MPI_COMM_WORLD, MPI_STATUS_IGNORE);
		}
		else if (wrank == destrank) {
		    MPI_Recv(morecv->memptr, msglen, MPI_DOUBLE, srcrank, iter,
			     MPI_COMM_WORLD, MPI_STATUS_IGNORE);
		    MPI_Send(mosend->memptr, msglen, vectype, srcrank, iter,
			     MPI_COMM_WORLD);
		}
	    }
	    t0 = MPI_Wtime() - t0;

	    /* Option to check values in receive buffer */
            checkData(options.checkData, options.checkOnHost,
		      options.checksync, options.stride, morecv, srcrank,
		      destrank, trial, msglen);

	    /* Save ntest info (keep only the largest time) */
	    BENV_NtestSaveInfo(options.ntestctx, lidx, ntest, t0);

	    /* Save timing info */
	    t0 = t0 / ntest;
	    if (trial >= 0) /* Only after the first run */
		BENV_TASetVal3(ta, 0, lidx, trial, t0);
	}
    }

    /* Process timing data */
    /* Noting to do here */
    /* Output data to file */
    if (wrank == srcrank) {
	/* temp while figuring out what to do */
	FILE *outfp;

	/* Output all of the data if requested */
	if (options.outRawName) {
	    outfp = fopen(options.outRawName, "w");
	    BENV_TAPrintRaw(outfp, ta /* Add option for format, including binary*/);
	    fclose(outfp);
	}

	outfp = fopen(options.outName, "w");
	BENV_TAEasyOutput(ta, options.taparms, outfp,
			  BENV_TA_MIN, 1,
			  options.msgsizes, "MPI Vector Pingpong Performance",
			  "Size (doubles)", "Time (sec)", 1, 1,
			  0, 0, "Doubles", 0);

	if (options.printNtest) {
	    /* Query: to a separate file? */
	    BENV_NtestPrintInfo(outfp, options.ntestctx, options.nMsgSizes,
				options.msgsizes);
	}
	fclose(outfp);
    }

    /* Free objects and exit */
    BENV_TAFree(ta);
    BENV_MemFree(mosend);
    BENV_MemFree(morecv);

    return 0;
}

int getOptions(int argc, char **argv, options_t *options)
{
    /* Set defaults */
    options->taparms  = BENV_TAPlotInit();
    options->taparms->terminalname = strdup("pdf");

    options->verbose       = 0;
//    options->printMap      = 0;
//    options->mapname       = 0;
    options->progress      = 0;
    options->nTrials       = 10;
    options->nMsgSizes     = 0;
    options->stride        = 1;
    options->msgsizes      = 0;
    options->outName       = 0;
    options->outRawName    = 0;
    options->checkData     = 0;
    options->checkOnHost   = 0;
    options->checksync     = 0;
    options->mtype         = MEMOBJ_MALLOC;

    BENV_HwdescCvarInit();

    for (int i=1; i<argc; i++) {
	int rc;
	/* Look for common options */
	rc = BENV_NtestArg(argc, argv, &i, 0, options->ntestctx);
	BENV_ARGCHECK(rc,"error in ntest options",return 1);
	rc = BENV_MemArg(argc, argv, &i, 0, &options->mtype);
	BENV_ARGCHECK(rc,"error in memobj options",return 1);
	rc = BENV_HwdescArg(argc, argv, &i, "-hw", &options->hwparms);
	BENV_ARGCHECK(rc,"error in hwdesc options",return 1);
	rc = BENV_TAPlotArg(argc, argv, &i, 0, options->taparms);
	BENV_ARGCHECK(rc,"error in taplot options",return 1);

	if      (strcmp(argv[i], "-v") == 0)  {
	    /* This allows multiple -v options to set higher levels of
	       debugging */
	    options->verbose++;
	}
	else if (strcmp(argv[i], "-check") == 0) {
	    options->checkData = 1;
	}
	else if (strcmp(argv[i], "-checkonhost") == 0) {
	    options->checkOnHost = 1;
	}
	else if (strcmp(argv[i], "-checksync") == 0) {
	    options->checksync = 1;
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
	else if (strcmp(argv[i], "-oraw") == 0) {
	    i++;
	    if (i < argc)
		options->outRawName = strdup(argv[i]);
	    else {
		fprintf(stderr, "-oraw missing value\n");
		fflush(stderr);
		return 1;
	    }
	}
	else if (strcmp(argv[i], "-help") == 0 ||
		 strcmp(argv[i], "-usage") == 0) {
	    printUsage();
	    return 1;
	}
	else if (strcmp(argv[i], "-progress") == 0) options->progress = 1;
	else {
	    int wrank;
	    MPI_Comm_rank(MPI_COMM_WORLD, &wrank);
	    if (wrank == 0) {
		fprintf(stderr, "Unrecognized option %s\n", argv[i]);
		printUsage();
		fflush(stderr);
	    }
	    return 1;
	}
    }

    /* Handle any defaults that are not set above */
    if (options->nMsgSizes == 0)
	options->msgsizes = BENV_GetSizesMult(1, 32*1024, 2.0,
					     &options->nMsgSizes);
    if (!options->outName)
	options->outName = strdup("vectest.dat");
    if (options->hwparms.printMap && !options->hwparms.mapname)
	options->hwparms.mapname = strdup("vectest.map");

    return 0;
}

void printUsage(void)
{
    fprintf(stderr, "\
vectest - Test MPI communication from CPU and GPUs\n");
    fprintf(stderr, "\
 -v - Set verbose output\n\
 -check - Check that the data is correctly received\n\
 -checkonhost - Move data from device to host and then check that the data\n\
                has been correctly received\n\
 -checksync - Serialize the check to improve readability\n\
 -sizes sizearg - Specify the number of doubles to send. May be a range,\n\
                  list, or combination\n\
 -stride n  - Stride for the vector types\n\
 -ntrials - Run each test this number of times\n\
 -o filename - Send output to the named file\n\
 -oraw filename - Send the raw data to the named file\n\
 -help or -usage - Print this information\n");
    BENV_NtestArgPrintUsage(stderr, 0);
    BENV_MemArgPrintUsage(stderr, 0);
    BENV_HwdescArgPrintUsage(stderr, 0, -1);
}
