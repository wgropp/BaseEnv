bin_PROGRAMS = pingpong vectest
LDADD = ../../libbenv.la

pingpong_SOURCES = pingpong.c pingtst.c
vectest_SOURCES = vectest.c pingtst.c

SUBDIRS = tests

# Automake doesn't support a conditional setting of xx_LINK.
# Need to add something like --Wno-override inorder to (even conditionally)
# redefine CCLD. You'd think -Wno-override would be the correct option,
# but it seems to need no-syntax
AUTOMAKE_OPTIONS=-Wno-override -Wno-syntax
if HAVE_CUDA
# Using libtool with nvcc is difficult. Just use a regular library
# FIXME: The library mpi_gtl_cuda is needed for MPICH support for GPU
# direct. This may not be needed or even correct for other platforms
# FIXME: May need to set
#  export MPICH_GPU_SUPPORT_ENABLED=1
# when linking programs
#LDADD += ../../libbenvcuda.a @CCCUDAFLAGS@ -lmpi_gtl_cuda -lcuda -lcudart
LDADD += ../../libbenvcuda.a @CCCUDAFLAGS@ @CUDA_LIBS@
# Override the linker for pingpong (This should really be a symbol for
# a value set by configure). See AUTOMAKE_OPTIONS above that are needed
# to suppress warnings caused by doing this
CCLD = mpic++
endif
if HAVE_HIP
LDADD += ../../libbenvhip.a -L$HIP_INSTALL_PATH/lib64 -lhip
CCLD = mpicc
endif

# Extensions to the automake Makefile to support use of doctext to
# create documentation
include $(abs_top_srcdir)/Makefile.doc
# Documentation targets
mandoc: $(mandoc_path1) $(SOURCES)
	$(DOCTEXT) $(DOCTEXT_MAN_OPTIONS) -mpath $(mandoc_path1) -ext 1 \
		$(abs_top_srcdir)/doc/common.txt $(SOURCES)
htmldoc: $(htmldoc_path1) $(SOURCES)
	$(DOCTEXT) $(DOCTEXT_HTML_OPTIONS) -mpath $(htmldoc_path1) \
		$(abs_top_srcdir)/doc/common.txt $(SOURCES)
texdoc: $(texdoc_path1) $(SOURCES)
	$(DOCTEXT) $(DOCTEXT_TEX_OPTIONS) -mpath $(texdoc_path1) \
		$(abs_top_srcdir)/doc/common.txt $(SOURCES)
