/*
 * dupe.h -- input de-duplicator
 */

#ifndef _DEPE_H
#define _DUPE_H

#include <string.h>
#include <stdint.h>
#include <time.h>

#include "uat.h"
#include "uthash.h"

#define DUPE_MAX_AGE		5000000		/* 5 seconds */

/*
 * a data type for holding duplicate checks on short downlink messages
 */
typedef struct {
        uint8_t data[UAT_LEN_DL_SHORT];
        uint64_t ts;
        UT_hash_handle hh;
} dupe_dl_short_t;


/*
 * a data type for holding duplicate checks on long downlink messages
 */
typedef struct {
        uint8_t data[UAT_LEN_DL_LONG];
        uint64_t ts;
        UT_hash_handle hh;
} dupe_dl_long_t;


int dupe_check_dl_short(uint8_t *);
int dupe_check_dl_long(uint8_t *);
int dupe_clean(void);

#endif
