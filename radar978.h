/*
 * radar.h -- a definition for ADS-B receiving stations ("radar")
 * Author: Michael J. Tubby B.Sc. MIET    mike@tubby.org
 */

#ifndef _RADAR_H
#define _RADAR_H

#include <stdio.h>
#include <stdint.h>

#include "defs.h"
//#include "stats.h"
//#include "telemetry.h"
#include "authtag.h"


#define RADAR978_PORT				5978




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
    uint64_t tms;		/* timestamp (milliseconds) */
    int8_t   rssi;		/* receiver signal strength */
    uint8_t  rs;		/* error correction bits */
} __attribute__((packed)) uat_header_t ;


/*
 * external functions
 */
void radar_process(uint8_t ts, int8_t rssi, uint8_t *buf, int size);
void radar_send_keepalive(void);

#endif
