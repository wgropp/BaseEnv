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
    int i, j, rc;
    int nvals, *mlens;
    double *tvals, *t2vals;
    const char *ltitles[5] = {"0", "50", "100", "150", 0};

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
    tvals = (double*)malloc(nvals*sizeof(double));
    for (i=0; i<nvals; i++) {
	tvals[i] = i*i;
    }
    BENV_TAPlotNewPlot(parms, "Test chart", "size (B)", "Time (sec)",
		       0, 0, 0, 0);
    BENV_TAPlotAddLinePlot(parms, nvals, mlens, tvals, 0, 0);
    BENV_TAPlotFinishPlot(parms);

    BENV_TAPlotNewPlot(parms, 0, 0, 0, 0, 0, 0, 0);

    /* Multiline test */
    t2vals = (double *)malloc(4*nvals*sizeof(double));
    for (j=0; j<4; j++) {
	for (i=0; i<nvals; i++) {
	    t2vals[idx2(i,j,nvals,4)] = j*50 + i*i;
	}
    }
    BENV_TAPlotAddMultilinePlot(parms, nvals, 4, "%.2e\t", 0, mlens, ltitles,
				0, t2vals);

    BENV_TAPlotClosePlot(parms);

    /* Candlestick output - multicandle stick */

    return 0;
}

void printUsage(FILE *fp)
{
    BENV_TAPlotArgPrintUsage(fp, 0);
}
