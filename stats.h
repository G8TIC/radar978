/*
 * stats.h -- stats for the ADS-B / radio
 *
 * Reminder: We cannot use time_t directly in messages as it varies in size
 * on different architectures
 *
 */

#ifndef _STATS_H
#define _STATS_H

#include <stdint.h>
#include "defs.h"

#define STATS_INTERVAL		900		/* send stats every 900 seconds = 15 minutes */
#define STATS_INITIAL		3		/* send first stats after three seconds */

/*
 * statistics structure
 */
typedef struct {
        uint32_t start;				/* start-up time for station */
        uint32_t now;				/* time for this message */

        uint64_t rx_dl_short;			/* short downlink messages*/
        uint64_t rx_dl_long;			/* long downlink messages */
        uint64_t rx_uplink;			/* uplink messages */

        uint64_t dupe_dl_short;			/* Duplicate downlink short messages */
        uint64_t dupe_dl_long;			/* Duplicate downlink long messages */
        uint64_t dupe_uplink;			/* Duplicate uplink messages */
        uint64_t dupes;				/* Overall duplicates */

        uint64_t tx_keepalive;			/* Keepalive messages sent to aggregator */
        uint64_t tx_dl_short;			/* Downlink short messages sent to aggregator */
        uint64_t tx_dl_long;			/* Downlink long messages sent to aggregator */
        uint64_t tx_uplink;			/* Uplink messages sent to aggregator */
        uint64_t tx_stats;			/* Stats messages (these) sent to aggregator */
        uint64_t tx_telemetry;			/* Telemetry sent to aggregator */

        uint64_t tx_count;			/* Total number of transmissions */
        uint64_t tx_bytes;			/* Total number of bytes transmitted */

} __attribute__((packed)) stats_t;


extern stats_t stats;


/*
 * exported functions
 */
void stats_init(int);
void stats_second(void);
void stats_send(void);

#endif

