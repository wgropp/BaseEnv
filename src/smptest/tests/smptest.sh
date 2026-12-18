#! /bin/bash

# Force 2 nodes. Otherwise, smptest may fail if it doesn't find two distinct
# nodes
mpiexec -n 12 ../smptest -hw-numnodes 2 -hw-forcedebug
