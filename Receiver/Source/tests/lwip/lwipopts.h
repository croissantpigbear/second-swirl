/* The firmware's own lwIP settings, plus a loopback so the test can be the browser too */
#include "../../src/lwipopts.h"
#define LWIP_NETIF_LOOPBACK 1
#define LWIP_HAVE_LOOPIF 1
#undef MEMP_NUM_TCP_PCB
#define MEMP_NUM_TCP_PCB 16         /* both ends live here */
#undef MEM_SIZE
#define MEM_SIZE 16000              /* twice the firmware's, again for both ends */
#undef PBUF_POOL_SIZE
#define PBUF_POOL_SIZE 40
#undef SYS_LIGHTWEIGHT_PROT
#define SYS_LIGHTWEIGHT_PROT 0
#define LWIP_TIMERS 1
#undef MEM_ALIGNMENT
#define MEM_ALIGNMENT 8                /* a 64-bit computer */
