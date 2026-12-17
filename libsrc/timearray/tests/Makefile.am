check_PROGRAMS = tarraytest gplottest gcandletest easytest
tarraytest_SOURCES = tarraytest.c
gplottest_SOURCES = gplottest.c
gcandletest_SOURCES = gcandletest.c
easytest_SOURCES = easytest.c

AM_CPPFLAGS = -I../../../include
LDADD = ../../../libbenv.la

TESTS = tarraytest.sh gplottest.sh gcandletest.sh easytest.sh

clean-local:
	rm -f tarray.dat tarray10.dat gf.dat gf.cmd *.pdf *.jpeg

# Tests do not contribute to the documentation, so only a empty target
# is included here
mandoc:
htmldoc:
