#! /bin/bash

mpiexec -n 2 ../dttest
mpiexec -n 2 ../dttest -tmin -tavg
