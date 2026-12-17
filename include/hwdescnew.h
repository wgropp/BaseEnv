#ifndef HWDESC_H_INCLUDED
#define HWDESC_H_INCLUDED 1

/*E hwdescKind - Kind of hardware object
  E*/
typedef enum { BENV_HWDESC_JOB=1, BENV_HWDESC_NODE,
	       BENV_HWDESC_SOCKET, BENV_HWDESC_NUMA,
	       BENV_HWDESC_CORE, BENV_HWDESC_OTHER }
    hwdescKind;

// These are defined so that they can be combined into a bit vector to
// to select multiple choices, and so that they are unique among Config,
// Assign, and Use

/*E hwdescConfigSrc - Source of a hardware configuration
  E*/
typedef enum { BENV_HWDESC_CONFIG_UNKNOWN=0,
	       BENV_HWDESC_CONFIG_HWLOC=0x10,
	       BENV_HWDESC_CONFIG_SYSCTL=0x20,
	       BENV_HWDESC_CONFIG_CPUINFO=0x40,
	       BENV_HWDESC_CONFIG_NUMANUMNODE=0x80,
	       BENV_HWDESC_CONFIG_MPI4=0x100,
	       BENV_HWDESC_CONFIG_MPI_SHARED=0x200,
	       BENV_HWDESC_CONFIG_ENV=0x400,
	       BENV_HWDESC_CONFIG_GIVEN=0x800,
	       BENV_HWDESC_CONFIG_ALL=0xFF0,
} hwdescConfigSrc;

/*E hwdescAssignSrc - Source of a hardware assignment information
  E*/
typedef enum { BENV_HWDESC_ASSIGN_UNKNOWN=0,
	       BENV_HWDESC_ASSIGN_GETCPU=0x1000,
	       BENV_HWDESC_ASSIGN_SCHEDGETCPU=0x2000,
	       BENV_HWDESC_ASSIGN_NUMAGETNODE=0x4000,
	       BENV_HWDESC_ASSIGN_MPI4=0x8000,
	       BENV_HWDESC_ASSIGN_MPI_SHARED=0x10000,
	       BENV_HWDESC_ASSIGN_POLICY=0x20000,
	       BENV_HWDESC_ASSIGN_HWLOC=0x40000,
	       BENV_HWDESC_ASSIGN_GIVEN=0x80000,
	       BENV_HWDESC_ASSIGN_ALL=0xFF000,
} hwdescAssignSrc;

/* Use these to control which methods BENV_Hwdesc_GetDescGeneral uses */
#define BENV_HWDESC_USE_DEBUG 0x1
#define BENV_HWDESC_USE_POLICY 0x2
#define BENV_HWDESC_USE_MPI4 0x4
#define BENV_HWDESC_USE_NODENAME 0x8
#define BENV_HWDESC_USE_ALL -1

/* Argument classes. See BENV_HwdescArgPrintUsage */
#define BENV_HWDESCARG_CORE 0x1
#define BENV_HWDESCARG_POLICY 0x2
#define BENV_HWDESCARG_DEBUGDECOMP 0x4
#define BENV_HWDESCARG_DEBUG 0x8

/*S hwdescObjInfo - Information about a hardware object

  Notes:
  Information about the hierarchy of objects, including the number of siblings,
  is computed from this data and may be found in 'hwdescMPIInfo'.

  The number of objects may reflect the total number of physical
  objects, which may exceed the number of objects available to the
  running program. Use the size of the relevant communicators (or the
  number of leaders) in the 'mpiinfo' structures for information about
  the available number of objects of a particular type.
S*/
typedef struct {
    int nobj,         /* Number of objects. If within a node, relative to
		         the node. */
	objidx;       /* Non-negative number of this object. May be in [0,nobj),
		         but may be larger */
    int rawnobj,      /* Raw value provided by csrc */
	rawobjidx;    /* Raw value provided by asrc */
    hwdescKind kind;
    hwdescConfigSrc csrc;
    hwdescAssignSrc asrc;
    const char *othersrc;  /* Escape for other kinds of sources */
} hwdescObjInfo;

/*S hwdescMPIInfo - Information about MPI representation of collections of
 processes, based on hardware heirarchies

Notes:
MPI Specific information, as well as information about colletions of processes.
Unlike the information in 'hwdescObjInfo', these provide information about the
running job and its processes on the hardware. For example, 'nSiblings' gives
the number of objects of the same type, such as nodes, or sockets on the same
node, on which the job is running. That might be fewer than the total number
of available nodes or sockets on a node that exist in the hardware.
S*/
typedef struct {
    MPI_Comm objcomm;       /* Communicator for all processes in the same
			       object */
    int nSiblings;          /* Number of objects with the same parent that
			       are part of this job. The number may be
			       less than the number of objects */
    int siblingNum;         /* Index of this communicator as one of the
			       siblings in the parent. Often this will
			       be the same as objidx, but may be different
			       if not all objects are being used in this job
			       Open question: or if the assignment isn't the
			       same. */
    int allsizeone;         /* True if all communicators at this level are
			       size 1 AND all are leaves (no elements
			       "below" this one); common for "core" hw type */
    int *leadersInParent;   /* For each sibling, rank in the parent of the
			       process with rank 0 in objcomm. Array of
			       size nSiblings */
    const char *descstr;    /* Name of MPI object, if not given by
			       objinfo.kind */
} hwdescMPIInfo;

/*S hwdescCtx - Hardware description context

  Notes:
 'Collinfo' could be a pointer to a structure that did not reference MPI
 and instead provided cross thread/process information, or supported some
 framework other than MPI. Actually implementing that would require updating
 the hwdesc code, which has many dependencies on MPI.
  S*/
typedef struct {
    int nlevel,         /* Number of levels defined; information in objinfo[i]
			   and collinfo[i], for 0<=i<nlevel */
	nAllocated;     /* Allocated size of arrays pointed at by objinfo and
			   collinfo */
    hwdescObjInfo *objinfo;  /* Basic information about hardware objects at
				each level */
    hwdescMPIInfo *collinfo; /* A hierarchy of MPI communicators for each
				level of the hardware hierarchy */
    const char *source;     // How the context was created (top level)
} hwdescCtx;

/* This is a structure that can be set by Args initialization routine (or
   from environment variables) and then passed to the GetDescGeneral routine
*/
/*S hwdescParms - Parameters for creating hwdescCtx
  S*/
typedef struct {
    const char *policy;    /* Scheduler policy string */
    int   nnobj;           /* Number of valid entries in nobjs */
    int   nobjs[4];        /* Number of objects: node/sockets/numa/core,
			      relative to the level above */
    /* The next two are needed for some of the nodeinfo routines */
    int rank,              /* rank of process *on node* (not rank in world) */
	nonnode;           /* number of threads/processes on the node */
    int   forcedebug;      /* true if hw routines should create hwdesc from
			      nobjs and/or policy */
    int   printMap;        /* True if process map should be printed */
    const char *mapname;   /* Name of file for process map */
} hwdescParms;

/* HW description (hwdesc/hwdescutil2.c) */
/* This is a distributed data structure for each process that identifies
   the process in a hierarchy of communicators, and provides information
   for communicating with the sibling communicators at each level.
   There is an hwdescCtx that containing pointers to arrays with all of the
   information.

   A typical description is:
   hwc.nlevel                     = 3
   hwc.nAllocated                 = 10
   hwc.objinfo[0].nobj            = 1
   hwc.objinfo[0].objidx          = 0
   hwc.objinfo[0].rawnobj         = 1
   hwc.objinfo[0].rawobjidx       = 0
   hwc.objinfo[0].kind            = BENV_HWDESC_JOB
   hwc.objinfo[0].csrc            =
   hwc.objinfo[0].asrc            =
   hwc.objinfo[0].othersrc        = NULL

   hwc.mpiinfo[0].objcomm         = MPI_COMM_WORLD
   hwc.mpiinfo[0].nSiblings       = 1
   hwc.mpiinfo[0].rankInParent    = 0
   hwc.mpiinfo[0].siblingNum      = 0
   hwc.mpiinfo[0].allsizeone      = 0
   hwc.mpiinfo[0].leadersInParent = NULL
   hwc.mpiinfo[0].descstr         = "COMM WORLD"

   hwc.objinfo[1].nobj            = number of nodes
   hwc.objinfo[1].objidx          = number of this node (node of calling
                                    process)
   hwc.objinfo[1].rawnobj         = 1
   hwc.objinfo[1].rawobjidx       = 0
   hwc.objinfo[1].kind            = BENV_HWDESC_NODE
   hwc.objinfo[1].csrc            =
   hwc.objinfo[1].asrc            =
   hwc.objinfo[1].othersrc        = NULL

   hwc.mpiinfo[1].objcomm         = Result from split COMM_TYPE_SHARED or
                                    unguided from comm
   hwc.mpiinfo[1].nSiblings       = number of nodes (use objinfo.nobj)
   hwc.mpiinfo[1].rankInParent    = number of this node (node of calling
                                    process) (use objinfo.objidx)
   hwc.mpiinfo[1].siblingNum      = 0 (what is this?? how is this different
                                    than objidx??)
   hwc.mpiinfo[1].allsizeone      = 0
   hwc.mpiinfo[1].leadersInParent = array of size nDistinct with ranks in the
                                    parent (comm_world in this case) of the
				    processes that have rank 0 in some
				    hwc.mpiinfo[1].objcomm
   hwc.mpiinfo[1].descstr         = NULL

   And so on for NUMA (optional) and core

   Important note on the meaning of nobj
   Within a node the interpretation of "the number of objects" is complicated.
   Some counts are over the entire node; for example, NUMA regions.
   Some are relative to each socket, for example, common specification of
   cores/socket (rather than cores per NUMA region).
*/

/*
 * We need to restrict the information that we hold, as some of this is
 * hard to get without communicating with other processes.
 * Typically, what is available is
 * 1. An "os number", relative to a node. E.g., a core number or NUMA number.
 * 2. A "logical number", also relative to a node. A logical number will be
 *    in a range from [0,number-of-objects)
 * 3. Number of objects on node. May be either total number of physical objects
 *    or the number allocated. E.g., If the scheduler only allocated a few
 *    cores, then that number may be given instead. A mix is possible; hwloc
 *    will give the number of allocated cores but the physical number of NUMA
 *    domains and sockets.
 *
 * Table of what is available:
 *                   assignment                         configuration
 *             node: os#                logical         total
 * getcpu            core, numa
 * sched_getcpu      core
 * hwloc             core, numa, socket core,numa,sock  core, numa, socket
 * sysctl                                               core, socket
 * envvar                                               core, numa, socket
 * policy            core, numa, socket
 *
 * What we need:
 * A tuple identifying a (thread/process) such that processes/threads
 * with the same tuple are on the same object. E.g., if the tuple is
 * (node,sock,numa,core) then the same (node,sock,numa) are in the same
 * numa region (if maybe different cores). The tuple values do *not*
 * need to be a specific range, at least for creating heirarchies
 *
 * Question: For printed output, we might like more information. This
 * should be a separate step, taking advantage of MPI communication
 */

hwdescCtx *BENV_HwdescCreateCtx(int nlevels);
int BENV_HwdescFreeCtx(hwdescCtx *hwc);
int BENV_HwdescValidate(MPI_Comm pcomm, hwdescCtx *hwc);

// Pass parms, even though not used?
int BENV_HwdescGetDescFromMPI(MPI_Comm comm, hwdescCtx *hwc);
int BENV_HwdescGetDescFromShared(MPI_Comm comm, hwdescCtx *hwc);
// Pass Parms instead???
int BENV_HwdescGetDescFromPolicy(MPI_Comm comm, const char *policy,
				 int np, int rank, int nnobj,
				 const int nobjs[], hwdescCtx *hwc);
// Pass Parms instead???
int BENV_HwdescGetDescFromDebug(MPI_Comm comm, int nvals, const int vals[],
				const char *policy, hwdescCtx *hwc);
int BENV_HwdescGetDescGeneral(MPI_Comm comm, int flags, hwdescParms *parms,
			      hwdescCtx **hwc);

int BENV_HwdescGetCoordTuple(MPI_Comm comm, hwdescCtx *hwc, int maxlevel,
			     int coords[], int sizes[], int *nlevels);

int BENV_HwdescFindCommonLevel(MPI_Comm comm, hwdescCtx *hwc, int maxlevel,
			       int *nlevels);
int BENV_HwdescFindObject(hwdescCtx *hwc, hwdescKind kind, int *objlevel,
			  int *isexact);
int BENV_HwdescCheckConsistentSizes(hwdescCtx *hwc, MPI_Comm comm,
				    int startlevel, int nlevel, int objormpi,
				    int *nvalid);

int BENV_HwdescPrintAll(FILE *fp, MPI_Comm pcomm, hwdescCtx *hwc, int depth);
int BENV_HwdescPrintLocal(FILE *fp, hwdescCtx *hwc, const char *prefix);
int BENV_HwdescPrintTuple(FILE *fp, MPI_Comm comm, hwdescCtx *hwc, int which);
const char *BENV_HwdescToStr(hwdescCtx *hwc);

const char *BENV_HwdescKindStr(hwdescKind kind);
const char *BENV_HwdescConfigStr(hwdescConfigSrc csrc);
const char *BENV_HwdescAssignStr(hwdescAssignSrc asrc);

int BENV_HwdescSaveDescToComm(hwdescCtx *hwc, MPI_Comm comm);
int BENV_HwdescGetDescFromComm(MPI_Comm comm, hwdescCtx **hwc);

/* Node information */
/* Lower level routines to determine information within a node */
#ifdef HAVE_HWLOC
int BENV_HwdescNodeConfigHwloc(void *context, hwdescCtx *hwc);
#endif
#ifdef HAVE_SYSCTLBYNAME
int BENV_HwdescNodeConfigSysctl(void *context, hwdescCtx *hwc);
#endif
#ifdef HAVE_PROC_CPUINFO
int BENV_HwdescNodeConfigCpuinfo(void *context, hwdescCtx *hwc);
#endif
int BENV_HwdescNodeConfigEnv(void *context, hwdescCtx *hwc);
int BENV_HwdescNodeConfigParm(hwdescParms *parms, hwdescCtx *hwc);
int BENV_HwdescNodeGetConfig(int flags, hwdescCtx *hwc);
#ifdef HAVE_GETCPU
int BENV_HwdescNodeInfoGetcpu(hwdescParms *parms, hwdescCtx *hwc);
#endif
#ifdef HAVE_SCHED_GETCPU
int BENV_HwdescNodeInfoSchedgetcpu(hwdescParms *parms, hwdescCtx *hwc);
#endif
//int BENV_HwdescNode_info_policy(void *context, hwdescNodeIdx_t *nidx);
int BENV_HwdescNodeInfoPolicy(hwdescParms *parms, hwdescCtx *hwc);
int BENV_HwdescNodeGetInfo(int flags, hwdescParms *parms, hwdescCtx *hwc);
int BENV_HwdescNodeGetSockNumaCore(hwdescCtx *hwc, int nobjs[3], int objidx[3]);
int BENV_HwdescGetNodeDesc(hwdescCtx *hwc, hwdescParms *parms, int flags);
int BENV_HwdescNodeSetCollinfo(MPI_Comm pcomm, hwdescCtx *hwc);

int BENV_HwdescNodeNormalize(hwdescCtx *hwc);
int BENV_HwdescNodeNormalizeConfig(hwdescCtx *hwc);
int BENV_HwdescNodeNormalizeAssign(hwdescCtx *hwc);
int BENV_HwlocNodeRawcpu(int *cpunum, int *numanum);
int BENV_HwlocUpdateCoreNuma(hwdescCtx *hwc, int cpunum, int numanum);

/* A version of MPI_Comm_split_unguided that may work even if MPI doesn't
   implment MPI_Comm_split_unguided */
int MPIX_Comm_split_unguided(MPI_Comm comm, int nrank, const char**desc,
			     MPI_Comm *newcomm);
const char *MPIX_Comm_split_method(MPI_Comm);

/* Standardized command line handling */
int BENV_HwdescArg(int argc, char **argv, int *argcnt, const char *prefix,
		   hwdescParms *parms);
int BENV_HwdescArgCore(int argc, char **argv, int *argcnt, const char *prefix,
		       int *printMap, const char **mapname);
void BENV_HwdescArgPrintUsage(FILE *fp, const char *prefix, int flags);
int BENV_HwdescArgConfig(const char *arg, const char *newname);
int BENV_HwdescArgPolicy(int argc, char **argv, int *argcnt,
			 const char *prefix, const char *envstr,
			 const char **policy);
int BENV_HwdescArgDebug(int argc, char **argv, int *argcnt,
			const char *prefix);
void BENV_HwdescGetPolicyArgUsage(FILE *fp, const char *prefix);

int BENV_HwdescArgDebugDecomp(int argc, char **argv, int *argcnt,
			      const char *prefix,
			      int *nnobj, int nobjs[], int *forcedebug);
void BENV_HwdescArgDebugDecompUsage(FILE *fp, const char *prefix);

int BENV_HwdescParmInit(hwdescParms *hwparm);
int BENV_HwdescParmUpdateFromEnv(hwdescParms *hwparm, const char *envbase);
int BENV_HwdescParmSetFromCvar(hwdescParms *hwparms);
int BENV_HwdescParmPrint(FILE *fp, hwdescParms *hwparm);
int BENV_HwdescCvarInit(void);
void BENV_HwdescCvarSet(const char *name, int value);
void BENV_HwdescCvarPrint(FILE *fp);

#endif
