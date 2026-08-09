/*
 * radar978.h -- a definition for ADS-B receiving stations ("radar")
 * Author: Michael J. Tubby B.Sc. MIET    mike@tubby.org
 */

#ifndef _RADAR_H
#define _RADAR_H

#include <stdio.h>
#include <stdint.h>

#include "defs.h"
#include "uat.h"
#include "stats.h"
#include "telemetry.h"
#include "authtag.h"


#define RADAR_PROTOCOL_VERSION		1

#define RADAR_TYPE_UNUSED		0
#define RADAR_TYPE_DOWNLINK_SHORT	1
#define RADAR_TYPE_DOWNLINK_LONG	2
#define RADAR_TYPE_UPLINK		16
#define RADAR_TYPE_KEEPALIVE		128
#define RADAR_TYPE_STATS		129
#define RADAR_TYPE_TELEMETRY		130



/*
 * some useful macros
 */
#ifndef min
#define min(a,b) (((a)<(b)) ? (a) : (b))
#endif

#ifndef max
#define max(a,b) (((a)>(b)) ? (a) : (b))
#endif

#ifndef pow2
#define pow2(a) (a*a)
#endif

typedef struct uat_header {
    uint8_t  ver;		/* protocol version */
    uint8_t  type;		/* message type */
    uint64_t key;		/* receiver API key */
    uint32_t seq;		/* message sequence number */
    uint64_t ts;		/* timestamp (milliseconds) */
} __attribute__((packed)) radar_header_t;



typedef struct {
    uint8_t  ver;			/* protocol version */
    uint8_t  type;              	/* message type */
    uint64_t key;               	/* receiver API key */
    uint32_t seq;               	/* message sequence number */
    uint64_t ts;	               	/* timestamp (micro-seconds) */
    
    int8_t   rssi;              	/* receiver signal strength */
    uint8_t  rs;                	/* error correction bits */
    uint8_t data[UAT_LEN_DL_SHORT];	/* UAT data */

    uint8_t atag[AUTHTAG_LEN];    	/* Authentication tag */
    
} __attribute__((packed)) radar_dl_short_t;


typedef struct {
    uint8_t  ver;			/* protocol version */
    uint8_t  type;              	/* message type */
    uint64_t key;               	/* receiver API key */
    uint32_t seq;               	/* message sequence number */
    uint64_t ts; 	              	/* timestamp (micro-seconds) */

    int8_t   rssi;              	/* receiver signal strength */
    uint8_t  rs;                	/* error correction bits */
    uint8_t data[UAT_LEN_DL_LONG];	/* UAT data */

    uint8_t atag[AUTHTAG_LEN];    	/* Authentication tag */
    
} __attribute__((packed)) radar_dl_long_t;


typedef struct {
    uint8_t  ver;                       /* protocol version */
    uint8_t  type;                      /* message type */
    uint64_t key;                       /* receiver API key */
    uint32_t seq;                       /* message sequence number */
    uint64_t ts;                        /* timestamp (micro-seconds) */

    uint8_t ver_hi;			/* version info */
    uint8_t ver_lo;
    uint8_t patch;

    uint8_t atag[AUTHTAG_LEN];		/* Authentication tag */

} __attribute__((packed)) radar_keepalive_t;


/*
 * radar message type: stats - statistics about messages observed on the radio channel (see stats.c,h)
 */
typedef struct {
        uint8_t  ver;			/* protocol version */
        uint8_t  type;              	/* message type */
        uint64_t key;               	/* receiver API key */
        uint32_t seq;               	/* message sequence number */
        uint64_t ts; 	              	/* timestamp (micro-seconds) */

        stats_t stats;			/* Radar (radio channel) statistics */

        uint8_t atag[AUTHTAG_LEN];	/* Authentication tag */
} __attribute__((packed)) radar_stats_t;


/*
 * radar message type: telemetry about operation of the receiver system (see telemetry.c,h)
 */
typedef struct {
        uint8_t  ver;			/* protocol version */
        uint8_t  type;              	/* message type */
        uint64_t key;               	/* receiver API key */
        uint32_t seq;               	/* message sequence number */
        uint64_t ts; 	              	/* timestamp (micro-seconds) */

        telemetry_t telemetry;		/* Receiver platform telemetry */

        uint8_t atag[AUTHTAG_LEN];	/* Authentication tag */
} __attribute__((packed)) radar_telemetry_t;



/*
 * external functions
 */
void radar_process_uat(int8_t rssi, uint8_t rs, uint64_t, uint8_t *buf, int size);
void radar_send_keepalive(void);
void radar_send_stats(void);
void radar_send_telemetry(void);



#endif
