/*
 * Copyright (C) by University of Illinois 2025
 */
#include "benvconf.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tarray.h"
#include "benvdbg.h"
#include "benvutil.h"

CDBGEDECL(ARGV);
CDBGDECL(TAPLOT);
CDBGFCALLDECL;

static int expandplotstr(TAPlotInfo *parms);
static const char *createrootname(const char *str);
static const char *createnewoutname(const char *rootname, const char *ext,
				    int cnt);
static int createdatalabels(TAPlotInfo *parms);
static int createdataheader(TAPlotInfo *parms, int ncols,
			    const char **dataylabels, const char **linelegends);

/* TODO: Either an option to convert to rate OR a separate routine.
   Note that for rate, need scaling of xval (e.g., typically need
   to multiply by sizeof(double)
   Scaling should be a double (e.g., to convert to GB/sec)
   Possible approach: Two more args: scaling and rate-or-time */

/*
  This file provides a set of routines that generate gnuplot commands
  and data files for generating line and candlestick plots for timing
  data.

  Low level routines
  Argument command line
      BENV_TAPlotArg
      BENV_TAPlotArgConfig
      BENV_TAPlotArgPrintUsage
  Create and free TAPlot structure
      BENV_TAPlotInit
      BENV_TAPlotFree
  Creating plots
      BENV_TAPlotNewPlot  - Combine these, allowing null for labels
                            (use current labels)

      BENV_TAPlotAddLinePlot,
      BENV_TAPlotAddMultiline,
      BENV_TAPlotAddCandlestickPlot - add a plot. Multiple plots can
                                       be added, creating additional
                                       output files

      BENV_TAPlotFinishPlot - Finsih a plot (since add line and add
                              candlestick can be called multiple times)

      BENV_TAPlotClosePlot - Finish all plots and close graphics
                             output files

  High level routines
  BENV_TAPlotEasyOutput

  A typical set of calls is
     parms = BENV_TAPlotInit
     BENV_TAPlotArg and BENV_TAPlotArgPrintUsage

     One of more sets of:
         BENV_TAPlotNewPlot
         BENV_TAPlotAdd...
         BENV_TAPlotFinishPlot

     BENV_TAPlotClosePlot
     BENV_TAPlotFree

  Chart and data labeling

 */

/* New routines */
static const char *arg_dfname = "-datafname";
static const char *arg_cmdfname = "-cmdfname";
static const char *arg_graphfname = "-graphfname";
static const char *arg_outtype = "-graphouttype";
static const char *arg_rootname = "-rootname";

static const char *createfnamefromroot(const char *rootname, const char *ext);
static int checkarg(int argc, const char *prefix, char *ap, const char *aname,
		    int curarg, int nargs);

/*@ BENV_TAPlotArg - Process command line arguments for TAplot (plots of timing data)

Input Parameters:
+ argc - Argument count
. argv - Argument vector
- prefix - Arguments have this prefix; may be null. See below

Input/output Parameter:
+ argcnt - pointer to the index of the current argument. Will be updated
 if an hwdesc parameter is found by the number of values read, not counting
 the argument itself.
- parms - pointer to a 'TAPlotInfo' object that is updated based on any
  arguments found.

.N returnvalue
  @*/
int BENV_TAPlotArg(int argc, char **argv, int *argcnt, const char *prefix,
		   TAPlotInfo *parms)
{
    int i = *argcnt, rc=0;
    char *ap = argv[i];

    CDBGV(ARGV,BASIC,"Starting TAPlotArg with prefix %s and next arg %s\n",
	  prefix, argv[*argcnt]);
     /* If prefix defined, check and skip over it if found */
    if (prefix) {
	const char *p=prefix;
	while (*ap && *p && *ap == *p) {
	    ap++; p++;
	}
	/* if we did not reach the end of prefix, we're done */
	if (*p) return 0;
    }

    //printf("Checking %s%s against %s for arg %d\n", prefix, ap, arg_dfname, i);
    if ((rc = checkarg(argc, prefix, ap, arg_dfname, i, 1)) > 0) {
	if (rc == 1) {
	    i++;
	    parms->datafname = strdup(argv[i]);
	}
	else return -1;
    }
    else if ((rc = checkarg(argc, prefix, ap, arg_cmdfname, i, 1)) > 0) {
	if (rc == 1) {
	    i++;
	    parms->cmdfname = strdup(argv[i]);
	}
	else return -1;
    }
    else if ((rc = checkarg(argc, prefix, ap, arg_graphfname, i, 1)) > 0) {
	if (rc == 1) {
	    i++;
	    parms->outfname = strdup(argv[i]);
	}
	else return -1;
    }
    else if ((rc = checkarg(argc, prefix, ap, arg_rootname, i, 1)) > 0) {
	if (rc == 1) {
	    i++;
	    parms->rootname = strdup(argv[i]);
	}
	else return -1;
    }
    else if ((rc = checkarg(argc, prefix, ap, arg_outtype, i, 1)) > 0) {
	if (rc == 1) {
	    i++;
	    parms->terminalname = strdup(argv[i]);
	}
	else return -1;
    }
    *argcnt = i;
    return rc;
}

/*@ BENV_TAPlotArgConfig - Configure argument names for TAPlot

Input Parameters:
+ arg - String matching defined names. See below
- newname - String with replacement argument name

.N returnvalue

Notes:
The known argument names are
.n
.n   dfname - Name for data file; default is -datafname
.n   cmdfname - Name for graphics command file; default is -cmdfname
.n   graphfname - Name for graphics output file; default is -graphfname
.n   rootname - Name to be used as the root name for the data file name,
    command file name, and graph file name. Default is -rootname
.n   output - Name of output graph type; default is -graphouttype
.n
  @*/
int BENV_TAPlotArgConfig(const char *arg, const char *newname)
{
    int rc = 0;
    if (strcmp(arg, "dfname") == 0) {
	arg_dfname = strdup(newname);
    }
    else if (strcmp(arg, "cmdfname") == 0) {
	arg_cmdfname = strdup(newname);
    }
    else if (strcmp(arg, "graphfname") == 0) {
	arg_graphfname = strdup(newname);
    }
    else if (strcmp(arg, "rootname") == 0) {
	arg_rootname = strdup(newname);
    }
    else if (strcmp(arg, "outtype") == 0) {
	arg_outtype = strdup(newname);
    }
    else {
	rc = 1;
    }
    return rc;
}

/*@ BENV_TAPlotArgPrintUsage - Print usage information for TAPlot command line
 arguments

Input Parameters:
+ fp - File pointer for output
- prefix - Prefix for arguments

.N returnvalue
@*/
int BENV_TAPlotArgPrintUsage(FILE *fp, const char *prefix)
{
    const char *p;
    if (prefix) p = prefix;
    else        p = "";
    fprintf(fp, "\
 %s%s - Name of the file for the graph data\n\
 %s%s - Name of the file for the plot commands\n\
 %s%s - Name of the file for the plot output\n\
 %s%s - Use this name to form the other filenames by adding an appropriate\n\
        extension\n",
	    p, arg_dfname, p, arg_cmdfname, p, arg_graphfname, p, arg_rootname);
    fprintf(fp, "\
 %s%s - Type of graphical output, e.g., pdf or jpeg\n",
	    p, arg_outtype);
    return 0;
}

/*@ BENV_TAPlotArgDebug - Look for debug options for TAPlot routines

Input Parameters:
+ argc - Argument count
. argv - Argument vector
- prefix - Arguments have this prefix; may be null. See below

Input/Output Parameter:
. argcnt - pointer to the index of the current argument. Will be updated
 if a taplot parameter is found by the number of values read, not counting
 the argument itself.

Return Value:
Returns 1 if a known argument value is found, zero otherwise.

Notes:
Recognizes the debug class - 'taplot'. Recognizes
'-debugclass' as the argument name. Currently, the prefix is ignored.
The class may be followed with ':b', ':d', or ':a' for basic, detail, or all
debug information respectively.

See also:
BENV_DebugArgClass, BENV_DebugArgRank
  @*/
int BENV_TAPlotArgDebug(int argc, char **argv, int *argcnt,
			const char *prefix)
{
    int rc=0;
    static const char *classes[] = { "taplot", };
    static int *classval[] = { &cvar_benv_TAPLOT_verbose, };

    CDBGV(ARGV,BASIC,"Starting TAPlotArgDebug with prefix %s and next arg %s\n",
	  prefix, argv[*argcnt]);
     /* FIXME: Ignore prefix or allow but not require? */
    /* Debug arg rank is not included so these routines can work without MPI */
    rc = BENV_DebugArgClass(argc, argv, argcnt, 1, classes, classval);
    if (rc == -1) {
	/* DebugArgClass returns -1 if class not recognized. Ignore */
	rc = 0;
    }

    CDBGV(ARGV,BASIC,"Ending TAPlotArgDebug rc=%d\n", rc);
    return rc;
}

/*@ BENV_TAPlotInit - Create and initialize a TAPlotInfo object

Return value:
A pointer to a 'TAPlotInfo' object that can be used in other calls. This
should be freed with 'BENV_TAPlotFree' when it is no longer needed. If for
some reason a 'TAPlotInfo' pointer cannot be returned, this routine returns
'NULL'.
  @*/
TAPlotInfo *BENV_TAPlotInit(void)
{
    TAPlotInfo *parms;

    CDBGFCALLENTER;
    parms = (TAPlotInfo *)malloc(sizeof(TAPlotInfo));
    if (parms) {
	parms->datafname    = 0;
	parms->cmdfname     = 0;
	parms->outfname     = 0;
	parms->terminalname = 0;
	parms->rootname     = 0;
	parms->dfp          = 0;
	parms->cmdfp        = 0;
	parms->dfcurindex   = -1;
	parms->plotnum      = -1;
	parms->chartxlabel  = 0;
	parms->chartylabel  = 0;
	parms->charttitle   = 0;
	parms->xaxisscale   = 0;
	parms->yaxisscale   = 0;

	parms->maxplotstr   = 16;
	parms->nplotstr     = 0;
	parms->plotstr      = (const char **)malloc(parms->maxplotstr*sizeof(const char *));
	parms->maxdatalabels = 16;
	parms->ndatalabels   = 0;
#if 0
	parms->dataylabels   = (const char **)malloc(parms->maxdatalabels*sizeof(const char *));
#endif
	parms->dataxlabel    = 0;
	parms->linelegends   = (const char **)malloc(parms->maxdatalabels*sizeof(const char *));
    }
    CDBGFCALLEXIT;
    return parms;
}

/*@ BENV_TAPlotNewPlot - Open plot files and initialize a new plot

Input Parameters:
+ parms - A 'TAPlotInfo' object
. title - The title for the graph. May be null.
. xlabel - The label for the xaxis. May be null.
. dataxlabel - The label for the x values in the data file. May be null.
. ylabel - The label for the yaxis. May be null.
. xscale - If 1, indicates log scaling for the x axis. 0 indicates linear scaling
. yscale - If 1, indicates log scaling for the y axis. 0 indicates linear scaling
- outfname - The new output file name. May be null; see notes

.N returnvalue

Notes:
If 'outfname' is NULL, generates a new output file name from the current
output file name or root file name. If this is the first call to
'BENV_TAPlotNewPlot', the generated file name comes from 'parms', and
is set by 'BENV_TAPlotArg', either explicitly or from the rootname. In
subsequent calls to ths routint, the generated name appends '-n',
i.e., '-1', the the name. For example, if the current output file name
is 'outgraph.pdf', then the new output file name will be
'outgraph-1.pdf' for the second time this routine is called.

The chart labels ('title', 'xlabel', and 'ylabel') are unchanged if NULL is
provided as the respecdtive argument. To delete a label and replace it
with no label, provide the empty string ('""'). The label on the data
file for the x values, 'dataxlabel', is also unchanged if NULL is
provided.

If 'xlabel' is non-NULL but 'dataxlabel' is NULL, the value of
'xlabel' will be used to label the data file.
  @*/
int BENV_TAPlotNewPlot(TAPlotInfo *parms, const char *title,
		       const char *xlabel, const char *ylabel,
		       const char *dataxlabel, int xscale, int yscale,
		       const char *outfname)
{
    CDBGFCALLENTER;

    /* Free any old data that is no longer meaningful */
    /* Plot strings (commands) */
    for (int i=0; i<parms->nplotstr; i++) {
	free((char *)parms->plotstr[i]);
    }
    parms->nplotstr = 0;

    /* We're starting a new plot.. Note that the first plot has
       plotnum == 0 */
    parms->plotnum++;

    /* Do any first time setup (rootname, outfname, open files) */
    if (parms->plotnum == 0) {
	/* First, create the rootname if we don't already have one */
	if (!parms->rootname) {
	    if (outfname)
		parms->rootname = createrootname(outfname);
	    else if (parms->outfname)
		parms->rootname = createrootname(parms->outfname);
	    /* QUERY: Provide a default rootname ? */
	}

	/* Get the initial file names, including output file name */
	if (parms->rootname) {
	    if (!parms->datafname)
		parms->datafname = createfnamefromroot(parms->rootname, "dat");
	    if (!parms->cmdfname)
		parms->cmdfname = createfnamefromroot(parms->rootname, "cmd");
	    if (!parms->outfname && parms->terminalname)
		parms->outfname = createfnamefromroot(parms->rootname,
						      parms->terminalname);
	}

	/* Confirm we have the filenames; error and exit otherwise */
	if (!parms->datafname || !parms->cmdfname) {
	    fprintf(stderr, "Missing data and/or command file name for TAPlot\n");
	    return 1;
	}
	if (!parms->outfname) {
	    fprintf(stderr, "Missing output file name for TAPlot\n");
	    return 1;
	}
	/* Open the files */
	/* QUERY: Why test on parms->dfp etc.? */
	if (!parms->dfp)
	    parms->dfp   = fopen(parms->datafname, "w");
	if (!parms->cmdfp)
	    parms->cmdfp = fopen(parms->cmdfname, "w");
	if (!parms->dfp || !parms->cmdfp) {
	    fprintf(stderr, "Could not open data (%s) and/or command (%s) file for TAPlot\n",
		    parms->datafname, parms->cmdfname);
	    return 1;
	}

	/* Initialize the graphics output. Currently, just set output
	   type */
	if (parms->terminalname)
	    fprintf(parms->cmdfp, "set terminal \"%s\"\n", parms->terminalname);
    }
    else {
	/* Confirm we have valid file descriptors */
	if (!parms->cmdfp || !parms->dfp) {
	    fprintf(stderr, "No valid FILE pointers in TAPlotNewPlot\n");
	    return 1;
	}

	/* On subsequent calls, we may need to create a new output
	   file name */
	if (parms->outfname) free((char *)parms->outfname);

	if (!outfname) {
	    if (!parms->rootname) {
		return 1;
	    }
	    parms->outfname = createnewoutname(parms->rootname,
					 parms->terminalname, parms->plotnum);
	}
	else
	    parms->outfname = strdup(outfname);
    }

    /* Add output file name to graphics commands */
    fprintf(parms->cmdfp, "set output \"%s\"\n", parms->outfname);

    /* Save the plot label and scaling information */
    if (title) {
	if (parms->charttitle) free((char *)parms->charttitle);
	if (title[0])
	    parms->charttitle = strdup(title);
	else
	    parms->charttitle = 0;
    }
    if (xlabel) {
	if (parms->chartxlabel) free((char *)parms->chartxlabel);
	if (xlabel[0])
	    parms->chartxlabel = strdup(xlabel);
	else
	    parms->chartxlabel = 0;
    }
    if (ylabel) {
	if (parms->chartylabel) free((char *)parms->chartylabel);
	if (ylabel[0])
	    parms->chartylabel = strdup(ylabel);
	else
	    parms->chartylabel = 0;
    }
    if (dataxlabel) {
	if (parms->dataxlabel) free((char *)parms->dataxlabel);
	if (xlabel[0])
	    parms->dataxlabel = strdup(dataxlabel);
	else
	    parms->dataxlabel = 0;
    }
    parms->xaxisscale = xscale;
    parms->yaxisscale = yscale;

    /* Add the char labels */
    if (parms->charttitle) {
	fprintf(parms->cmdfp, "set title \"%s\"\n", parms->charttitle);
    }
    if (parms->chartxlabel) {
	fprintf(parms->cmdfp, "set xlabel \"%s\"\n", parms->chartxlabel);
    }
    if (parms->chartylabel) {
	fprintf(parms->cmdfp, "set ylabel \"%s\"\n", parms->chartylabel);
    }

    CDBGFCALLEXIT;
    return 0;
}

/*@ BENV_TAPlotClosePlot - Close any files associated with a plot

Input Parameters:
. parms - A 'TAPlotInfo' object

.N returnvalue
@*/
int BENV_TAPlotClosePlot(TAPlotInfo *parms)
{
    CDBGFCALLENTER;
    if (parms->dfp) {
	fclose(parms->dfp);
	parms->dfp = 0;
    }
    if (parms->cmdfp) {
	fclose(parms->cmdfp);
	parms->cmdfp = 0;
    }
    CDBGFCALLEXIT;
    return 0;
}

/*@ BENV_TAPlotAddLinePlot - Add a single line plot to a graph

Input Parameters:
+ parms - A 'TAPlotInfo' object
. nval  - Number of x values and y values
. xval  - X values. Must be integer
. yval  - Y values
. linelegend - Label to use for line. May be null.
- dataylabel - Label to use for y values in data output. May be null.


.N returnvalue

Notes:
Adds a single line plot to the graph. This routine may be called multiple
times to create a plot with multiple line graphs.

Uses the 'dataxlabel' (or 'chartxlabel' if 'dataxlabel' is null) from
'parms' to label the X values in the data file.

@*/
int BENV_TAPlotAddLinePlot(TAPlotInfo *parms, int nval, const int *xval,
			   const double *yval, const char *linelegend,
			   const char *dataylabel)
{
    int cmdlen, i, rc=0;
    char *cmd;

    CDBGFCALLENTER;
    if (!parms->dfp || !parms->cmdfp) {
	rc = 1;
	goto fn_exit;
    }

    /* Add the data to the data file */
    if (parms->dfcurindex >= 0) fputs("\n\n", parms->dfp);
    CDBGV(TAPLOT,BASIC,"Adding %d data for line plot\n", nval);
#if 0
    if ((linelegend || dataylabel) &&
	(parms->dataxlabel || parms->chartxlabel)) {
	fprintf(parms->dfp, "#%s\t%s\n",
		parms->dataxlabel ? parms->dataxlabel : parms->chartxlabel,
		dataylabel ? dataylabel : linelegend);
    }
#else
    createdataheader(parms, 1, &dataylabel, &linelegend);

#endif
    for (i=0; i<nval; i++)
	fprintf(parms->dfp, "%d\t%e\n", xval[i], yval[i]);
    parms->dfcurindex++;

    cmdlen = strlen(parms->datafname);
    if (linelegend)
	cmdlen += strlen(linelegend);
    cmdlen += 256;
    cmd = (char *)malloc(cmdlen*sizeof(char));
    if (!cmd) {
	rc = 1;
	goto fn_exit;
    }
    /* FIXME: Build from pieces so can remove index 0 */
    if (linelegend)
	snprintf(cmd, cmdlen, "'%s' index %d with lines title \"%s\"", parms->datafname,
		 parms->dfcurindex, linelegend);
    else
	snprintf(cmd, cmdlen, "'%s' index %d with lines notitle", parms->datafname,
		 parms->dfcurindex);

    CDBGV(TAPLOT,DETAIL,"Adding plot command #%d %s\n", parms->nplotstr, cmd);
    if (parms->nplotstr >= parms->maxplotstr) {
	if (expandplotstr(parms)) {
	    rc = 1;
	    goto fn_exit;
	}
    }
    parms->plotstr[parms->nplotstr] = cmd;
    parms->nplotstr++;

fn_exit:
    CDBGFCALLEXIT;
    return rc;
}

/*@ BENV_TAPlotAddCandlestickPlot - Add a candlestick plot to a graph

Input Parameters:
+ parms - A 'TAPlotInfo' object
. nval  - Number of x values and y values
. xval  - X values. Must be integer
. linelegend - Label to use for candlestick plot. May be null.
- qval  - Quartile values. There are 5 values for each x value; thus this
          array must have '5*nval' values.

.N returnvalue

Notes:
Adds a single candlestick plot to the graph. This routine may be called multiple
times to create a plot with multiple cnadlestick graphs.
@*/
int BENV_TAPlotAddCandlestickPlot(TAPlotInfo *parms, int nval, const int *xval,
				  const double *qvals, const char *linelegend)
{
    int i, cmdlen, rc=0;
    char *cmd;

    CDBGFCALLENTER;
    if (!parms->dfp || !parms->cmdfp) {
	rc = 1;
	goto fn_exit;
    }

    /* Add data to the data file */
    if (parms->dfcurindex >= 0) {
	fputs("\n\n", parms->dfp);
    }

    CDBGV(TAPLOT,BASIC,"Adding %d quartile data\n", nval);
    if (linelegend) {
	fprintf(parms->dfp, "#%s\n", linelegend);
    }
    if (parms->dataxlabel || parms->chartxlabel) {
	fprintf(parms->dfp, "#%s\tbox_min\twhisker_min\twhisker_high\tbox_high\tmedian\n", parms->dataxlabel ? parms->dataxlabel : parms->chartxlabel);
    }
    for (i=0; i<nval; i++) {
	/* x box_min, whisker_min  whisker_high  box_high median */
	fprintf(parms->dfp, "%d\t%e\t%e\t%e\t%e\t%e\n", xval[i],
		qvals[1], qvals[0], qvals[4], qvals[3], qvals[2]);
	qvals += 5;
    }
    parms->dfcurindex++;
    cmdlen = strlen(parms->datafname);
    if (linelegend)
	cmdlen += strlen(linelegend);
    cmdlen += 256;
    cmd = (char *)malloc(cmdlen*sizeof(char));
    if (!cmd) {
	rc = 1;
	goto fn_exit;
    }
    /* Because we add graphs, we don't know if we'll need to identify
     * which data set using the 'index n' option. To give the maximum
     * flexibility, we always include the 'index n' option, even for
     * the first one (index 0).
     * Within a plot command, we use '' instead of '%s' with the file
     * name, as this is more concise. */
    if (linelegend)
	snprintf(cmd, cmdlen, "'%s' index %d using 1:2:3:4:5 with candlesticks title \"%s\",\
 '' index %d using 1:6:6:6:6 with candlesticks lt -1 lw 2 notitle",
		 parms->datafname, parms->dfcurindex, linelegend,
		 parms->dfcurindex);
    else
	snprintf(cmd, cmdlen, "'%s' index %d using 1:2:3:4:5 with candlesticks notitle,\
 '' index %d using 1:6:6:6:6 with candlesticks lt -1 lw 2 notitle",
		 parms->datafname, parms->dfcurindex, parms->dfcurindex);

    if (parms->nplotstr >= parms->maxplotstr) {
	if (expandplotstr(parms)) {
	    rc = 1;
	    goto fn_exit;
	}
    }
    CDBGV(TAPLOT,DETAIL,"Adding plot command #%d %s\n", parms->nplotstr, cmd);
    parms->plotstr[parms->nplotstr] = cmd;
    parms->nplotstr++;
fn_exit:
    CDBGFCALLEXIT;
    return rc;
}

/*@ BENV_TAPlotFinishPlot - Add the commands to draw the plot

Input Parameter:
. parms - A 'TAPlotInfo' object

.N returnvalue

Notes:
This routine must be called to cause a plot to be created.
@*/
int BENV_TAPlotFinishPlot(TAPlotInfo *parms)
{
    CDBGFCALLENTER;
    if (!parms->dfp || !parms->cmdfp) {
	CDBGFCALLEXIT;
	return 1;
    }

    if (parms->nplotstr == 0) {
	fprintf(stderr, "%s: No plots to finish!\n", __func__);
	CDBGFCALLEXIT;
	return 1;
    }
    /* Add plot commands */
    if (parms->xaxisscale || parms->yaxisscale) {
	fprintf(parms->cmdfp, "set logscale %s%s\n",
		parms->xaxisscale ? "x" : "", parms->yaxisscale ? "y" : "");
    }
    fputs("plot ", parms->cmdfp);
    for (int i=0; i<parms->nplotstr; i++) {
	fputs(parms->plotstr[i], parms->cmdfp);
	if (i != parms->nplotstr-1)
	    fputs(", ", parms->cmdfp);
    }
    fputc('\n', parms->cmdfp);
    CDBGFCALLEXIT;
    return 0;
}

static const char *createfnamefromroot(const char *rootname, const char *ext)
 {
    size_t rlen, extlen;
    char *nname;

    rlen = strlen(rootname);
    extlen = strlen(ext);
    nname = (char *)malloc((rlen + extlen + 2)*sizeof(char));
    if (!nname) return 0;
    snprintf(nname, rlen+extlen+2, "%s.%s", rootname, ext);
    return nname;
}

/* ToDo:
   Still need to be able to add a multiline plot as a TA table, then plot
   the individual lines, with line titles
 */

/*
 * Check for aname [args] Returns:
 * 0 arg not found
 * 1 arg and arguments found
 * 2 arg found, but insufficient arguments
 *
 * Use:
 * if ((rc = checkarg(...) > 0) {
 *    if (rc == 1) set values
 *    else return -1
 */
static int checkarg(int argc, const char *prefix, char *ap, const char *aname,
		    int curarg, int nargs)
{
    if (strcmp(ap, aname) == 0) {
	if (curarg + nargs < argc) return 1;
	fprintf(stderr, "%s%s missing value\n", prefix ? prefix : "",
		aname);
	fflush(stderr);
	return 2;
    }
    return 0;
}

/*
  Multiline plot:

 plot 'datafile' [ index n ] using 1:2 with lines, '' using 1:3 with lines, '' using 1:4 with lines, etc.

 Build by adding "'' [ index n ] using 1:%d with lines title "" " for each data set added,
 or for each column of a table

 Output 2d table. Here's what smptest does now:

	BENV_TAExtractData(timing, BENV_TA_MIN, si, ei, dvals);
	// Print the column headings
	fprintf(fp, "\nInts");
	for (nr=0; nr<options.nProcNum; nr++)
	    fprintf(fp, "\t%-8d", options.nprocarray[nr]);
	fprintf(fp, "\n");
	// Print the data
	BENV_UtilPrintDouble2D(fp, ei[1]-si[1]+1, ei[0]-si[0]+1, "%.2e\t",
			       1, options.msgsizes, dvals);

My choice is to take dvals and the sizes.
*/

/*@ BENV_TAPlotAddMultilinePlot - Add multiple line plots with a single call

Input Parameters:
+ parms - A 'TAPlotInfo' object
. nrows,ncols - Data represents an nrows x ncols 2D array.
. fmt - printf format to use for each element. May be null, in which case
  '"%e\t"' is used
. transpose - Output the transpose of the data if true. That is, arr is
   treated as declared as arr[ncols,nrows] if true.
. rowlabel - Array of integer values to label each row on the left. There
   are 'nrows' entries. See notes.
. linelegend - Label for each line data on the graph; this is an array of size
 'ncols'. May be null
. dataylabels - Label for each line data, in the data file. May be null
- arr - Array of data. This is an array of size 'nrows' * 'ncols'. See notes.

.N returnvalue

Notes:
The data is in contiguous storage, ordered as
 '(0,0),(0,1),...,(0,ncols-1),(1,0)...(nrows-1,ncols-1)'.
Output order depends on the value of 'transpose'. For 'transpose' false (0),
each row contains the next ncols consecutive entries in the array
 (column-major).
For 'transpose' true (non-zero), the consecutive entries are rows rather than
columns (row-major).

A newline is output at the end of each row (all values of the rightmost index).

If 'rowlabel' is non-null, then 'rowlabel[i]' will be used to label the ith row,
starting from 0. A tab will separate the integer rowlabel from the values from
'arr'.

The output of the data is performed by 'BENV_UtilPrintDouble2D' and
these notes duplicate the description given in that routine.

@*/
int BENV_TAPlotAddMultilinePlot(TAPlotInfo *parms, int nrows, int ncols,
				const char *fmt, int transpose, int *rowlabel,
				const char *linelegends[],
				const char *dataylabels[], double *arr)
{
    int rc=0;

    CDBGFCALLENTER;
    if (!parms->dfp || !parms->cmdfp) {
	rc = 1;
	goto fn_exit;
    }

    /* Add data to the data file */
    if (parms->dfcurindex >= 0) {
	fputs("\n\n", parms->dfp);
    }
    parms->dfcurindex++;
    /* Add header */
#if 0
    if (parms->dataylabels && ! parms->dataxlabel) {
	fprintf(stderr, "WARNING: parms->dataxlabel NULL but parms->dataylabels is not NULL!\n");
	/* A warning, not an error, so we continue */
    }
#endif

    /* Use chart labels for data labels if not provided */
    createdatalabels(parms);

    createdataheader(parms, ncols, dataylabels, linelegends);
#if 0
    if (parms->dataxlabel) {
	fprintf(parms->dfp, "#%s\t", parms->dataxlabel);
	if (dataylabels) {
	    for (int i=0; i<ncols; i++) {
		if (dataylabels[i])
		    fprintf(parms->dfp, "%s\t", dataylabels[i]);
	    }
	}
	else if (linelegends) {
	    for (int i=0; i<ncols; i++) {
		if (linelegends[i])
		    fprintf(parms->dfp, "%s\t", linelegends[i]);
	    }
	}
	fputc('\n', parms->dfp);
    }
#endif
    BENV_UtilPrintDouble2D(parms->dfp, nrows, ncols, fmt, transpose,
			   rowlabel, arr);

    /* Add plot commands */
#if 1
    //logscale added when plot command output
#else
    if (parms->xaxisscale || parms->yaxisscale) {
	fprintf(parms->cmdfp, "set logscale %s%s\n",
		parms->xaxisscale ? "x" : "", parms->yaxisscale ? "y" : "");
    }
#endif
#if 1
    for (int i=0; i<ncols; i++) {
	int cmdlen;
	char *cmd;
	cmdlen = strlen(parms->datafname);
	if (linelegends && linelegends[i]) cmdlen += strlen(linelegends[i]);
	cmdlen  += 256;
	cmd = (char *)malloc(cmdlen*sizeof(char));
	if (!cmd) {
	    rc = 1;
	    goto fn_exit;
	}
	if (linelegends && linelegends[i])
	    snprintf(cmd, cmdlen, "'%s' index %d using 1:%d with lines title \"%s\"", (i==0) ? parms->datafname : "", parms->dfcurindex, i+2, linelegends[i]);
	else
	    snprintf(cmd, cmdlen, "'%s' index %d using 1:%d with lines notitle", (i==0) ? parms->datafname : "", parms->dfcurindex, i+2);

	if (parms->nplotstr >= parms->maxplotstr) {
	    if (expandplotstr(parms)) {
		rc = 1;
		goto fn_exit;
	    }
	}
	CDBGV(TAPLOT,DETAIL,"Adding plot command #%d %s\n",
	      parms->nplotstr, cmd);
	parms->plotstr[parms->nplotstr] = cmd;
	parms->nplotstr++;
    }
#else
    fprintf(parms->cmdfp, "plot '%s' ", parms->datafname);
    /* We don't know whether there will be additional data sets added,
       and gnuplot's default is *not* "index 0" */
//    if (parms->dfcurindex > 0) {
	fprintf(parms->cmdfp, "index %d ", parms->dfcurindex);
//    }
    for (int i=0; i<ncols; i++) {
	if (i > 0) {
//	    if (parms->dfcurindex > 0)
		fprintf(parms->cmdfp, "'' index %d ", parms->dfcurindex);
//	    else
//		fputs("'' ", parms->cmdfp);
	}
	fprintf(parms->cmdfp, "using 1:%d with lines", i+2);
	if (linelegends && linelegends[i])
	    fprintf(parms->cmdfp, " title '%s'", linelegends[i]);
	else
	    fputs(" notitle", parms->cmdfp);
	if (i < ncols-1) fputs(", ", parms->cmdfp);
	else             fputc('\n', parms->cmdfp);
    }
#endif
fn_exit:
    CDBGFCALLEXIT;
    return rc;
}

/*@ BENV_TAPlotFree - Free a TAPlotInfo structure

Input Parameter
. parms - A 'TAPlotInfo' object

Notes:
Also closes and open graphics files, using 'BENV_TAPlotClosePlot'.

See also:
BENV_TAPlotClosePlot
  @*/
int BENV_TAPlotFree(TAPlotInfo *parms)
{
    CDBGFCALLENTER;
    BENV_TAPlotClosePlot(parms);
    if (parms->charttitle) free((char *)parms->charttitle);
    if (parms->chartxlabel) free((char *)parms->chartxlabel);
    if (parms->chartylabel) free((char *)parms->chartylabel);
    if (parms->datafname) free((char *)parms->datafname);
    if (parms->cmdfname) free((char *)parms->cmdfname);
    if (parms->outfname) free((char *)parms->outfname);
    if (parms->plotstr) {
	for (int i=0; i<parms->nplotstr; i++) {
	    free((char *)parms->plotstr[i]);
	}
	free(parms->plotstr);
    }
    if (parms->linelegends) {
	for (int i=0; i<parms->ndatalabels; i++) {
#if 0
	    if (parms->dataylabels[i])
		free((char *)parms->dataylabels[i]);
#endif
	    if (parms->linelegends[i])
		free((char*)parms->linelegends[i]);
	}
#if 0
	free(parms->dataylabels);
#endif
	free(parms->linelegends);
    }
    if (parms->dataxlabel) free((char *)parms->dataxlabel);
    free(parms);
    CDBGFCALLEXIT;
    return 0;
}

/* TODO:
   Define an interface for labels and log scaling
   Define an interface to output multiple plots. Could be some combination
   of set output newfilename and set multiplot:

   set multiplot layout rows,columns [rowsfirst | columnsfirst] \
         [title "pagetitle"] [scale x,y] (and some others)
   upto rows*columns plot commands
   unset multiplot

   for set output filename, will need a template for the output file names,
   e.g., outputfile = "myfile-%d" (force the extension to be the type).

   Define an interface for data labels. Exploit the data labels in the existing
   interface, as those are needed already.
 */

static int expandplotstr(TAPlotInfo *parms)
{
    parms->maxplotstr += 16;
    parms->plotstr = (const char **)
	realloc(parms->plotstr, parms->maxplotstr*sizeof(const char *));
    if (!parms->plotstr) {
	return 1;
    }
    return 0;
}

static const char *createrootname(const char *str)
{
    int flen;
    const char *p, *p2, *rstr;
    char *pf;
    p = (const char *)strrchr(str, '.');
    if (p) {
	flen = p - str + 1;
    }
    else {
	flen = strlen(str);
	p = str + flen;
    }
    pf = (char *)malloc(flen+1);   // Add the null
    if (!pf) return 0;
    rstr = (const char *)pf;
    p2 = str;
    while (pf < p) {*pf++ = *p2++; }
    *pf=0;

    return rstr;
}

/* Create a new outfname from the rootname, with -n after the name */
static const char *createnewoutname(const char *rootname, const char *ext,
				    int cnt)
{
    int nflen = strlen(rootname) + 12 + strlen(ext);
    char *nfname = (char *)malloc(nflen);
    if (!nfname) return 0;
    snprintf(nfname, nflen, "%s-%d.%s", rootname, cnt, ext);

    return nfname;
}

/*@ BENV_TAEasyOutput - Simplified output routine for programs using
   the timing array (TA) package

Input Parameters:
+ ta -
.+ parms - A 'TAPlotInfo' object
. dfp -
. whichmask - Indicates whether to output minimum, maximum, or average
 times. May be combined. See notes
. doquartiles - Add information about test quartiles, with one table
 per test group
. xvals - Values for the x-axis. See notes
. title - Chart title. May be null
. xlabel - Label for the x-axis. See notes
. xscale - If 1, indicates log scaling for the x axis. 0 indicates linear scaling
- yscale - If 1, indicates log scaling for the y axis. 0 indicates linear scaling
. linelegends - Labels for the groups of tests, given in the 0th index
 of the timing array entries. May be NULL.
. linelegendsasint - Integer values to use to label the lines. May be
 NULL, in which case 'ylabels??' will be used if non-null.
. dataxlabel - String to label the data column of the x data. If NULL,
 will use 'xlabel'
- dataylabels - Array of character strings to label the data columns. If
 NULL, will use 'linelegendsasint' or 'linelegends'.

.N Returnvalue

Notes:

'dataylabels' is provided to allow shorter names for the data columns,
with 'linelegends' used for the legend on the graph. Similarly,
'dataxlabel' provides a shorter label for the x value in the data file.

See also:
BENV_TAPlotNewPlot, BENV_TAPlotAddMultilinePlot, BENV_TAExtractData,
BENV_TAPlotAddMultilinePlot
   @*/
int BENV_TAEasyOutput(TActx *ta, TAPlotInfo *parms, FILE *dfp,
		      int whichmask, int doquartiles, int *xvals,
		      const char *title,
		      const char *xlabel, const char *ylabel,
		      int xscale, int yscale,
		      const char **linelegends, int *linelegendsasint,
		      const char *dataxlabel, const char **dataylabels)
{
    int si[3], ei[3], mask, i, freelabels=0, rc=0;
    double *dvals;
    const char *masklabels[] = { "Minimum Time", "Maximum Time", "Average Time" };
    const int maskops[] = { BENV_TA_MIN, BENV_TA_MAX, BENV_TA_AVG } ;

    CDBGFCALLENTER;
    /* For now, confirm that the ta has 2 or 3 components */
    if (ta->ndims > 3) {
	fprintf(stderr, "TAEasyOutput only handles TActx with at most 3 dimensions\n");
	rc = 1;
	goto fn_exit;
    }

    /* Create the labels for the lines from an integer array if needed */
    if (!linelegends && linelegendsasint) {
	freelabels = 1;
	linelegends = (const char **)malloc(ta->dims[0]*sizeof(char *));
	if (!linelegends) {
	    BENVi_MallocErr("linelegends", ta->dims[0], "char *");
	    rc = 1;
	    goto fn_exit;
	}
	for (i=0; i<ta->dims[0]; i++) {
	    char *str = (char *)malloc(11*sizeof(char));
	    snprintf(str, 11, "%d", linelegendsasint[i]);
	    linelegends[i] = str;
	}
    }

    if (parms) {
	BENV_TAPlotNewPlot(parms, title, xlabel, ylabel, dataxlabel,
			   xscale, yscale, 0);
    }

    /* Analyze the results - e.g., look at data across processes,
       compute data quartiles for each size */
    /* Output results, including graph commands (if parms is not null) */
    si[0] = si[1] = si[2]= 0;
    ei[0] = ta->dims[0]-1;
    ei[1] = ta->dims[1]-1;
    ei[2] = ta->dims[2]-1;
    dvals = (double *)malloc(ta->dims[0]*ta->dims[1]*sizeof(double));
    if (!dvals) {
	BENVi_MallocErr("Working array", ta->dims[0]*ta->dims[1], "double");
	rc = 1;
	goto fn_exit;
    }
    CDBGV(TAPLOT,ALL,"whichmask=%x\n", whichmask);
    mask = 1;
    for (i=0; i<3; i++) {
	if (whichmask & mask) {
	    fprintf(dfp, "%s:\n", masklabels[i]);
	    BENV_TAExtractData(ta, maskops[i], si, ei, dvals);
	    if (xlabel || dataxlabel) {
		fprintf(dfp, "%s\t", dataxlabel ? dataxlabel : xlabel);
		if (linelegends) {
		    for (int j=0; j<ta->dims[0]; j++) {
			fprintf(dfp, "%s\t", linelegends[j]);
		    }
		}
		fputc('\n', dfp);
	    }
	    BENV_UtilPrintDouble2D(dfp, ta->dims[1], ta->dims[0], "%.2e\t",
				   1, xvals, dvals);
	    if (parms) {
		/* ? Separate plot for each mask value ? */
		BENV_TAPlotAddMultilinePlot(parms, ta->dims[1], ta->dims[0],
					    "%.2e\t", 1, xvals,
					    linelegends, dataylabels, dvals);
	    }
	}
	mask <<= 1;
    }
    if (parms)
	BENV_TAPlotFinishPlot(parms);

    if (doquartiles) {
	double *dq = (double *)malloc(5*ta->dims[1]*sizeof(double));
	if (!dq) {
	    BENVi_MallocErr("Quartile data", 5*ta->dims[1], "double");
	    rc = 1;
	    goto fn_exit;
	}
	fprintf(dfp, "Quartiles for each test\n");
	if (parms)
	    BENV_TAPlotNewPlot(parms, title, xlabel, ylabel, dataxlabel,
			       xscale, yscale, 0);
	for (i=0; i<ta->dims[0]; i++) {
	    if (linelegends && linelegends[i])
		fprintf(dfp, "%s\n", linelegends[i]);
	    if (xlabel || dataxlabel)
		fprintf(dfp, "%s\tMin\tQuartile 2\tMedian\tQuartile 4\tMax\n",
			dataxlabel ? dataxlabel : xlabel);
	    /* si,ei[0] are the tests */
	    si[0] = i; ei[0] = i;
	    BENV_TAExtractQuartiles(ta, si, ei, dq);
	    BENV_UtilPrintDouble2D(dfp, ta->dims[1], 5, "%.2e\t", 0,
				   xvals, dq);
	    if (parms) {
		BENV_TAPlotAddCandlestickPlot(parms, ta->dims[1], xvals, dq,
					      linelegends ? linelegends[i] : 0);
	    }
	}
	free(dq);
	if (parms)
	    BENV_TAPlotFinishPlot(parms);
    }

    /* Leave files and parms open incase additional plots are desired */
    fflush(dfp);
    free(dvals);
    if (freelabels) {
	for (i=0; i<ta->dims[0]; i++) {
	    free((char *)linelegends[i]);
	}
	free(linelegends);
    }
fn_exit:
    CDBGFCALLEXIT;
    return rc;
}

/* Fill the data labels from the chart/legend labels */
static int createdatalabels(TAPlotInfo *parms)
{
    if (parms->chartxlabel && !parms->dataxlabel) {
	parms->dataxlabel = strdup(parms->chartxlabel);
    }
#if 0
    for (int i=0; i<parms->ndatalabels; i++) {
	if (parms->linelegends[i] && !parms->dataylabels[i])
	    parms->dataylabels[i] = strdup(parms->linelegends[i]);
    }
#endif
    return 0;
}

/* Add the header for a data table */
static int createdataheader(TAPlotInfo *parms, int ncols,
			    const char **dataylabels, const char **linelegends)
{
    /* Only generate a header if there is a label for the x column */
    if (parms->dataxlabel || parms->chartxlabel) {
	fprintf(parms->dfp, "#%s\t",
		parms->dataxlabel ? parms->dataxlabel : parms->chartxlabel);

	for (int i=0; i<ncols; i++) {
	    const char *ylabel="";
	    if (dataylabels && dataylabels[i])
		ylabel = dataylabels[i];
	    else if (linelegends && linelegends[i])
		ylabel = linelegends[i];
	    fprintf(parms->dfp, "%s\t", ylabel);
	}
	fputc('\n', parms->dfp);
    }
    return 0;
}
