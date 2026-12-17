#define _GNU_SOURCE
#include <stdlib.h>
#include <stdio.h>
#ifdef USE_MPI
#include "mpi.h"
#include "seq.h"
#endif
#include "hwloc.h"

typedef struct {
    int nobj,
	objidx,
	rawidx;
} hwinfo;

int BENVi_HwdescNodeHwlocSiblingCount(hwloc_obj_t obj);
int BENVi_HwdescNodeHwlocCousinCount(hwloc_obj_t obj);
int BENVi_HwdescNodeHwlocCousinIdxCheck(hwloc_obj_t obj);
int logindexofcpu(hwloc_topology_t hw);
int getcorepersocket(void);
void inithwinfo(hwinfo*hw);
static int verbose = 0;

/* This is a test code to explore the use of hwloc with MPI and
   scheduler-allocated nodes */
int main(int argc, char **argv)
{
    hwinfo coreinfo, numainfo, sockinfo;
    hwloc_topology_t hwtopology;
    hwloc_obj_t obj, sockobj=0, coreobj=0, groupobj=0;
    int getcpu_core, getcpu_numa;
    int rc, sched_cpu, logicalcpu2, corespersock;

#ifdef USE_MPI
    MPI_Init(0,0);
#endif

    inithwinfo(&coreinfo);
    inithwinfo(&numainfo);
    inithwinfo(&sockinfo);

    /* Also use getcpu */
    rc = getcpu(&getcpu_core, &getcpu_numa);
    sched_cpu = sched_getcpu(); // where *this thread* is right now

    corespersock = getcorepersocket();

    hwloc_topology_init(&hwtopology);
    hwloc_topology_load(hwtopology);

    logicalcpu2 = logindexofcpu(hwtopology);
    fprintf(stdout, "Logical core is %d\n", logicalcpu2);

#ifdef USE_MPI
    BENV_SeqBegin(MPI_COMM_WORLD);
#endif
    fprintf(stdout, "cores per socket (total) = %d\n", corespersock);

    obj = hwloc_get_obj_by_type(hwtopology, HWLOC_OBJ_PU, logicalcpu2);
    while (obj) {
	const char *typename = hwloc_obj_type_string(obj->type);
	int nsib = BENVi_HwdescNodeHwlocSiblingCount(obj);
	int ncousin = BENVi_HwdescNodeHwlocCousinCount(obj);
	//nobj = hwloc_get_nbobjs_by_type(hwtopology, obj->type);
	fprintf(stdout,
		"%s osindex=%d, logicalindex=%d, nsib=%d, ncousin=%d\n",
		typename, obj->os_index, obj->logical_index, nsib, ncousin);

	switch (obj->type) {
	case HWLOC_OBJ_SOCKET:
	    sockobj = obj;
	    sockinfo.nobj      = nsib;
	    sockinfo.rawidx    = sockobj->os_index;
	    sockinfo.objidx    = sockobj->logical_index;
	    break;
	case HWLOC_OBJ_CORE:
	    /* Cores are special. hwloc will only give the number of
	       scheduler-allocated cores */
	    //int tcores = hwloc_get_nbobjs_by_type(hwtopology, HWLOC_OBJ_CORE);
	    coreobj = obj;
	    /* The os_index may be relative to a node or to a socket. */
	    coreinfo.rawidx = coreobj->os_index;
	    coreinfo.nobj   = ncousin;
	    coreinfo.objidx = coreobj->logical_index;
	    break;
	case HWLOC_OBJ_GROUP:
	    groupobj = obj;
	    numainfo.nobj   = ncousin;
	    if (groupobj->os_index >= 0)
		numainfo.rawidx    = groupobj->os_index;
	    else
		numainfo.rawidx    = groupobj->logical_index;
	    numainfo.objidx = groupobj->logical_index;
	    break;
	default:
	    break;
	}
	obj = obj->parent;
    }

    /* Print a summary */
    fprintf(stdout, "getcpu\n\tnuma\t-\t%d\t-\n\tcore\t-\t%d\t-\n",
	    getcpu_numa, getcpu_core);
    fprintf(stdout, "sched_getcpu\n\tcore\t-\t%d\t-\n", sched_cpu);

    fprintf(stdout, "type\tn node\tidx\traw idx\n");
    fprintf(stdout, "sock\t%d\t%d\t%d\n",
	    sockinfo.nobj, sockinfo.objidx, sockinfo.rawidx);
    fprintf(stdout, "numa\t%d\t%d\t%d\n",
	    numainfo.nobj, numainfo.objidx, numainfo.rawidx);
    fprintf(stdout, "core\t%d\t%d\t%d\n",
	    coreinfo.nobj, coreinfo.objidx, coreinfo.rawidx);

    fflush(stdout);
#ifdef USE_MPI
    BENV_SeqEnd(MPI_COMM_WORLD);

    MPI_Finalize();
#endif
    return 0;
}

int BENVi_HwdescNodeHwlocSiblingCount(hwloc_obj_t obj)
{
    hwloc_obj_t nobj;
    int sibcount = 1;
    nobj = obj->next_sibling;
    while (nobj) {
	sibcount++;
	nobj = nobj->next_sibling;
    }
    nobj = obj->prev_sibling;
    while (nobj) {
	sibcount++;
	nobj = nobj->prev_sibling;
    }
    return sibcount;
}

// Debuging routine to look at os_index. Not currently used.
int BENVi_HwdescNodeHwlocCousinIdxCheck(hwloc_obj_t obj)
{
    hwloc_obj_t nobj;
    int cousincount = BENVi_HwdescNodeHwlocCousinCount(obj);
    int *flags=0;
    int rc = 0;

    flags = calloc(cousincount,sizeof(int));

    if (obj->os_index >= 0 && obj->os_index < cousincount)
	flags[obj->os_index]++;
    else {
	fprintf(stderr, "Cousin os_index=%d, not in [0,%d)\n",
		obj->os_index, cousincount);
	rc++;
    }

    nobj = obj->next_cousin;
    while (nobj) {
	if (nobj->os_index >= 0 && nobj->os_index < cousincount)
	    flags[nobj->os_index]++;
	else {
	    fprintf(stderr, "Cousin os_index=%d, not in [0,%d)\n",
		    nobj->os_index, cousincount);
	    rc++;
	}
	nobj = nobj->next_cousin;
    }
    nobj = obj->prev_cousin;
    while (nobj) {
	if (nobj->os_index >= 0 && nobj->os_index < cousincount)
	    flags[nobj->os_index]++;
	else {
	    fprintf(stderr, "Cousin os_index=%d, not in [0,%d)\n",
		    nobj->os_index, cousincount);
	    rc++;
	}
	nobj = nobj->prev_cousin;
    }
    for (int i=0; i<cousincount; i++) {
	if (flags[i] != 1) {
	    fprintf(stderr, "flags[%d] = %d\n", i, flags[i]);
	    rc++;
	}
    }
    return rc;
}

int BENVi_HwdescNodeHwlocCousinCount(hwloc_obj_t obj)
{
    hwloc_obj_t nobj;
    int cousincount = 1;
    nobj = obj->next_cousin;
    while (nobj) {
	cousincount++;
	nobj = nobj->next_cousin;
    }
    nobj = obj->prev_cousin;
    while (nobj) {
	cousincount++;
	nobj = nobj->prev_cousin;
    }
    return cousincount;
}

int logindexofcpu(hwloc_topology_t hw)
{
    hwloc_cpuset_t cpuset;
    hwloc_obj_t obj;
    char *cpuset_str;

    // Get the CPU binding of the calling process
    cpuset = hwloc_bitmap_alloc();
    hwloc_get_cpubind(hw, cpuset, HWLOC_CPUBIND_PROCESS);

    // Get the OS index of the bound CPU
    int os_index = hwloc_bitmap_first(cpuset);

    hwloc_bitmap_asprintf(&cpuset_str, cpuset);
    fprintf(stdout, "os_index of cpuset is %d, cpuset=%d\n",
	    os_index, cpuset_str);
    free(cpuset_str);

    // Retrieve the logical index using the OS index
    obj = hwloc_get_pu_obj_by_os_index(hw, os_index);
    int logical_index = obj->logical_index;

    // Clean up
    hwloc_bitmap_free(cpuset);
    return logical_index;
}

int getcorepersocket(void)
{
    hwloc_topology_t topology;
    int cores;

    /* Information on all cores */
    hwloc_topology_init(&topology) ;
    if (hwloc_topology_set_flags(
            topology, HWLOC_TOPOLOGY_FLAG_INCLUDE_DISALLOWED) < 0) {
        hwloc_topology_destroy(topology);
        return -1;
    }
    if (hwloc_topology_load(topology) < 0) {
        hwloc_topology_destroy(topology);
        return -1;
    }
    // or HWLOC_OBJ_SOCKET for older hwloc (like the ones I'm using)
    unsigned packages = hwloc_get_nbobjs_by_type(topology, HWLOC_OBJ_SOCKET);
    for (unsigned i = 0; i < packages; ++i) {
        hwloc_obj_t package =
            hwloc_get_obj_by_type(topology, HWLOC_OBJ_SOCKET, i);

        cores = hwloc_get_nbobjs_inside_cpuset_by_type(
            topology, package->cpuset, HWLOC_OBJ_CORE);

        printf("Package %u: %d cores\n", i, cores);
    }

    hwloc_topology_destroy(topology);
    return cores;
}

void inithwinfo(hwinfo*hw)
{
    hw->nobj   = 0;
    hw->objidx = -1;
    hw->rawidx = -1;
}
