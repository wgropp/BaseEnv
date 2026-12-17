#ifndef TARRAY_H_INCLUDED
#define TARRAY_H_INCLUDED 1

#define MAX_TA_DIMS 5

typedef struct {
    double *data;
    int    ndims, dims[MAX_TA_DIMS];
} TActx;

/*
 * Note we don't save the dataylabels because they are output with the
 * data on each call to add data. We do save the linelegends in case they
 * are needed for legends, and the xlabel is saved because all plots (on the
 * same graph/page) should use the same xlabel for the data.
 */
typedef struct {
    const char *datafname,     /* Name of data file */
	*cmdfname,             /* Name of plot command file */
	*outfname,             /* Name of graphics output file */
	*terminalname,         /* Name of gnuplot terminal type */
	*rootname;             /* Root name, can be used to define other
				  file names */
    FILE *dfp,                 /* FILE for datafname */
	*cmdfp;                /* FILE for cmdfname */
    const char **plotstr;      /* Plot commands */
    int nplotstr,              /* Number of plot commands in plotstr */
	maxplotstr;            /* Size of plotstr (number of available
				  pointer slots) */
    int dfcurindex;            /* Current index in data type (-1 for no data) */
    /* ??? Use */
    int plotnum;               /* Plot number; only relevant if multiple
				  separate plots are created (and typically
			          separate files) */
    /* Labels. Chart, Legend, and data file labels */
    const char *chartxlabel,   /* x axis label string on graph */
	*chartylabel,          /* y axis label string on graph */
	*charttitle;           /* Title of graph */
    const char *dataxlabel;    /* Label for the x data (first column) */
    const char/* **dataylabels,*/
        **linelegends;         /* Labels for the lines (y values) of plots */
    int ndatalabels,           /* Number of data labels and legends defined */
	maxdatalabels;         /* Size of datalabels (like plotstr) */
    int xaxisscale, yaxisscale; /* linear or log scaling for each axis */
} TAPlotInfo;

/*E TAreduce - Reduction types for a timing array
  E*/
typedef enum { BENV_TA_MIN=0x1, BENV_TA_MAX=0x2, BENV_TA_AVG=0x4 } TAreduce;

TActx *BENV_TAInit3(int, int, int);
TActx *BENV_TAInit(int, int []);
int BENV_TASetVal3(TActx *, int, int, int, double);
int BENV_TASetVal5(TActx *, int, int, int, int, int, double);
void BENV_TAFree(TActx *);

int BENV_TAPrintRaw(FILE *fp, TActx *ta);
int BENV_TAExtractData(TActx *ta, TAreduce r, int si[], int ei[], double *d);
int BENV_TAExtractQuartiles(TActx *ta, int si[], int ei[], double *dq);

int BENV_TAFindQuartiles(int n, int stride, const double *vals,
			 double quartiles[5]);

/* Graphing routines */
#if 0
/* Old routines */
int BENV_TAPrintCandlestickData(FILE *fp, int n, const int *xval,
			const double *qvals);
int BENV_TAPlotCandlestickData(FILE *datafp, FILE *cmdfp, const char *dfname,
			       int n, const int *xval, const double *qvals);
int BENV_TAPlotMultiCandlestickData(FILE *cmdfp, const char *dfname,
				    int idx, const char *title);
#endif
/* New routines */
int BENV_TAPlotArg(int argc, char **argv, int *argcnt, const char *prefix,
		   TAPlotInfo *parms);
int BENV_TAPlotArgConfig(const char *arg, const char *newname);
int BENV_TAPlotArgPrintUsage(FILE *fp, const char *prefix);
int BENV_TAPlotArgDebug(int argc, char **argv, int *argcnt,
			const char *prefix);
TAPlotInfo *BENV_TAPlotInit(void);
int BENV_TAPlotFree(TAPlotInfo *);
int BENV_TAPlotNewPlot(TAPlotInfo *parms, const char *title,
		       const char *xlabel, const char *ylabel,
		       const char *dataxlabel, int xscale, int yscale,
		       const char *outfname);
int BENV_TAPlotClosePlot(TAPlotInfo *parms);
int BENV_TAPlotAddLinePlot(TAPlotInfo *parms, int nval, const int *xval,
			   const double *yval, const char *linetitle,
			   const char *dataylabel);
int BENV_TAPlotAddCandlestickPlot(TAPlotInfo *parms, int nval, const int *xval,
				  const double *qvals, const char *linelegend);
int BENV_TAPlotFinishPlot(TAPlotInfo *parms);
int BENV_TAPlotAddMultilinePlot(TAPlotInfo *parms, int n0, int n1,
				const char *fmt, int transpose, int *rowlabel,
				const char *linelegend[],
				const char *dataylabels[], double *arr);

int BENV_TAEasyOutput(TActx *ta, TAPlotInfo *parms, FILE *dfp,
		      int whichmask, int doquartiles, int *xvals,
		      const char *title,
		      const char *xlabel, const char *ylabel,
		      int xscale, int yscale,
		      const char **linelegends, int *linelegendsasint,
		      const char *dataxlabel, const char **dataylabels);

#endif
