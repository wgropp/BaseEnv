/* -*- Mode: C; c-basic-offset:4 ; -*- */
/*
 * Copyright (C) by University of Illinois 2026
 */

/* Test of the generic hw description routines, with both per process and
   collective output */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mpi.h"
#include "benvconf.h"
#include "benvutil.h"
#include "benvmpiutil.h"
#include "hwdescnew.h"
#include "seq.h"

void printUsage(void);

int main(int argc, char **argv)
{
    hwdescParms parms;
    hwdescCtx *hwc;
    int i, rc, wrank, wsize;

    MPI_Init(&argc, &argv);
    MPI_Comm_rank(MPI_COMM_WORLD, &wrank);
    MPI_Comm_size(MPI_COMM_WORLD, &wsize);
    BENV_DebugPostMPIInit();

#if 0
    /* Initialize parms */
    parms.policy     = "B:B";
    parms.nnobj      = 4;
    parms.nobjs[0]   = 1;
    parms.nobjs[1]   = 2;
    parms.nobjs[2]   = 4;   /*numa regions */
    parms.nobjs[3]   = 8;   /* 32 cores on a chip, 8 per NUMA */
    parms.forcedebug = 0;
    parms.printMap   = 0;
    parms.mapname    = 0;
#endif
    BENV_HwdescParmInit(&parms);
    /* Update the parms structure from the environment, if present */
    BENV_HwdescParmUpdateFromEnv(&parms, 0);

    /* Get arguments */
    for (i=1; i<argc; i++) {
	rc = BENV_DebugArgCommon(argc, argv, &i);
	BENV_ARGCHECK(rc,"error in debug options", return 1);
	rc = BENV_DebugArgRank(argc, argv, &i);
	BENV_ARGCHECK(rc,"error in debug rank", return 1);
	rc = BENV_HwdescArg(argc, argv, &i, 0, &parms);
	BENV_ARGCHECK(rc,"Error in hwdesc options", return 1);
	if (strcmp(argv[i], "-usage") == 0) {
	    if (wrank == 0)
		printUsage();
	}
	else {
	    if (wrank == 0) {
		fprintf(stderr, "Unrecognized option %s\n", argv[i]);
		fflush(stderr);
		printUsage();
		MPI_Abort(MPI_COMM_WORLD, 1);
	    }
	}
    }

//    printf("About to get hwdesc...\n"); fflush(stdout);
    if (wrank == 0) {
	/* Print to values in parms */
	printf("Parms:\n");
	BENV_HwdescParmPrint(stdout, &parms);
	printf("Cvar values:\n");
	BENV_HwdescCvarPrint(stdout);
	fflush(stdout);
    }
    /* Get a hw context */
    rc = BENV_HwdescGetDescGeneral(MPI_COMM_WORLD, BENV_HWDESC_USE_ALL, &parms,
				   &hwc);
    if (rc) {
	fprintf(stderr, "Error return from GetDescGeneral: %d\n", rc);
	fflush(stderr);
    }

    /* Update the rawidx for core and numa */
    int cpunum, numanum;
    BENV_HwlocNodeRawcpu(&cpunum, &numanum);
    BENV_HwlocUpdateCoreNuma(hwc, cpunum, numanum);

    if (wrank == 0) {
	fprintf(stdout, "Per process hwc contents:\n");
    }
    BENV_SeqBegin(MPI_COMM_WORLD);
    BENV_HwdescPrintLocal(stdout, hwc, 0);
    fflush(stdout);
    BENV_SeqEnd(MPI_COMM_WORLD);

    BENV_HwdescPrintAll(stdout, MPI_COMM_WORLD, hwc, 0);

    BENV_CollPrintFmt(stdout, MPI_COMM_WORLD, 0, "OS CPU=%d and NUMA=%d\n",
		      cpunum, numanum);

    BENV_HwdescFreeCtx(hwc);
    if (wrank == 0) { printf("About to finalize\n"); fflush(stdout); }
    MPI_Finalize();
    return 0;
}

void printUsage(void)
{
    fprintf(stderr, "gentest [-usage]\n");
    BENV_HwdescArgPrintUsage(stderr, 0, -1);
}
