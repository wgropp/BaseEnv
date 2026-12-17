all-local:
	$(MAKE) benv.pdf

PDFLATEX = pdflatex

.tex.pdf:
	$(PDFLATEX) $<
	-bibtex $*
	-makeindex $*
	if (logfile=`basename $< .tex`.log && grep -q 'Rerun to get cross' $$logfile) ; then \
	$(PDFLATEX) $< ; fi
	if (logfile=`basename $< .tex`.log && grep -q 'Rerun to get cross' $$logfile) ; then \
	$(PDFLATEX) $< ; fi
benv.pdf: benv.tex hwdesc.tikz taplotgraph.tikz taplotdata.tikz

htmldoc:
mandoc:
texdoc: benv.pdf

clean-local:
	rm -f benv.aux benv.log benv.out benv.toc
