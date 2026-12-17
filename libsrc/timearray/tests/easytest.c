#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "benvutil.h"
#include "tarray.h"
#include "arrindex.h"

void printUsage(FILE *);
int main(int argc, char **argv)
{
    TAPlotInfo *taparms;
    TActx *timing, *timing1;
    FILE *fp;
    int i, rc;
    int nvals, *mlens;
    double *tvals;
    const char *labels[] = { "Set 1", "Set 2" };
    int ntrials=10;

    taparms = BENV_TAPlotInit();
    /* Set defaults */
    taparms->terminalname = strdup("pdf");
    for (i=1; i<argc; i++) {
	rc = BENV_TAPlotArg(argc, argv, &i, 0, taparms);
	BENV_ARGCHECK(rc,"error in plot options", return 1);
	rc = BENV_TAPlotArgDebug(argc, argv, &i, 0);
	BENV_ARGCHECK(rc,"error in debugclass options", return 1);
	rc = BENV_DebugArgCommon(argc, argv, &i);
	BENV_ARGCHECK(rc,"error in debug options", return 1);
	printUsage(stderr);
	return 1;
    }

    mlens = BENV_GetSizesMult(1, 1024, 2.0, &nvals);
    tvals = (double*)malloc(nvals*sizeof(double));
    timing = BENV_TAInit(2, nvals, ntrials);
    /* Create timing values */
    for (i=0; i<nvals; i++) {
	tvals[i] = i*i;
	for (int trial=0; trial<ntrials; trial++) {
	    double tt=tvals[i]*(1 + (trial-ntrials/2)*(trial-ntrials/2)*.01);
	    BENV_TASetVal3(timing,0,i,trial,tt);
	    BENV_TASetVal3(timing,1,i,trial,tt*1.2);
	}
    }

    timing1 = BENV_TAInit(1, nvals, ntrials);
    /* Create timing values */
    for (i=0; i<nvals; i++) {
	tvals[i] = i*i*i;
	for (int trial=0; trial<ntrials; trial++) {
	    double tt=tvals[i]*(1 + (trial-ntrials/2)*(trial-ntrials/2)*.01);
	    BENV_TASetVal3(timing1,0,i,trial,tt);
	}
    }

    fp = fopen("etest.txt", "w");
    int asvals[] = { 1, 2 };
    BENV_TAEasyOutput(timing, taparms, fp, BENV_TA_MIN, 1,
		      mlens, "Test Chart", "Size (doubles)", "Time (sec)", 1, 1,
		      /*labels*/0, /*0*/asvals, "Doubles", 0);

    /* Test of a single line */
    BENV_TAEasyOutput(timing1, taparms, fp, BENV_TA_AVG, 1, mlens,
		      "Test Chart2", "Size (doubles)", "Time (sec)", 1, 1,
		      0, 0, "Doubles", 0);

    BENV_TAPlotClosePlot(taparms);
    BENV_TAPlotFree(taparms);
    BENV_TAFree(timing);
    BENV_TAFree(timing1);
    fclose(fp);

    return 0;
}

void printUsage(FILE *fp)
{
    BENV_TAPlotArgPrintUsage(fp, 0);
}
