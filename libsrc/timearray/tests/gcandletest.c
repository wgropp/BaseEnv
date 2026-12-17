#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "benvutil.h"
#include "tarray.h"
#include "arrindex.h"

void printUsage(FILE *);
int main(int argc, char **argv)
{
    TAPlotInfo *parms;
    TActx *timing;
    int i, trial, rc;
    int nvals, *mlens;
    int si[3], ei[3];
    double tval, *qvals, *arr;

    parms = BENV_TAPlotInit();
    /* Set defaults */
    parms->terminalname = strdup("pdf");
    for (i=1; i<argc; i++) {
	rc = BENV_TAPlotArg(argc, argv, &i, 0, parms);
	BENV_ARGCHECK(rc,"error in plot options", return 1);
	printUsage(stderr);
	return 1;
    }

    mlens = BENV_GetSizesMult(1, 1024, 2.0, &nvals);
    qvals = (double *)malloc(5*nvals*sizeof(double));
    timing = BENV_TAInit(2, nvals, 10);
    for (i=0; i<nvals; i++) {
	tval = mlens[i]*1.1;
	for (trial=0; trial<10; trial++) {
	    double tt=tval*(1 + (trial-5)*(trial-5)*.01);
	    BENV_TASetVal3(timing,0,i,trial,tt);
	    BENV_TASetVal3(timing,1,i,trial,tt*1.2);
	}
    }
    /* Candlestick output - multicandle stick */
    BENV_TAPlotNewPlot(parms, "Test chart", "size (B)", "Time (sec)",
		       0, 1, 0, 0);

    si[0] = 0;    ei[0] = 1;
    si[1] = 0;    ei[1] = nvals-1;
    si[2] = 0;    ei[2] = 10-1;
    BENV_TAExtractQuartiles(timing, si, ei, qvals);
    BENV_TAPlotAddCandlestickPlot(parms, nvals, mlens, qvals, "t1");

    si[0] = 1;    ei[0] = 1;
    BENV_TAExtractQuartiles(timing, si, ei, qvals);
    BENV_TAPlotAddCandlestickPlot(parms, nvals, mlens, qvals, "t2");

    BENV_TAPlotFinishPlot(parms);

    BENV_TAPlotNewPlot(parms, 0, 0, 0, 0, 1, 0, 0);

    arr = (double *)malloc(2*nvals*sizeof(double));
    si[0] = 0;    ei[0] = 1;
    const char *linelabels[2] = { "t1", "t2" };
    BENV_TAExtractData(timing, BENV_TA_MIN, si, ei, arr);
    BENV_TAPlotAddMultilinePlot(parms, nvals, 2, "%.2e\t", 1, mlens,
				linelabels, 0, arr);
    BENV_TAPlotFinishPlot(parms);
    free(arr);

    BENV_TAPlotClosePlot(parms);

    free(qvals);
    BENV_TAPlotFree(parms);
    return 0;
}

void printUsage(FILE *fp)
{
    BENV_TAPlotArgPrintUsage(fp, 0);
}
