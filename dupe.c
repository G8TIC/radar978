/*
 * dupe.c -- input processing: duplicate message checking
 */

#include <stdio.h> 
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <sys/time.h>

#include "ustime.h"
#include "qerror.h"
#include "uthash.h"
#include "uat.h"
#include "dupe.h"


extern int debug;

uint32_t count_dl_short = 0;
uint32_t count_dl_long = 0;


/*
 * a list of duplicate messages
 */
dupe_dl_short_t *dupe_short = NULL;
dupe_dl_long_t  *dupe_long  = NULL;


/*
 * dupe_check_dl_short() - duplicate message checking for downlink short messages
 */
int dupe_check_dl_short(uint8_t *data)
{
        dupe_dl_short_t *dp;				/* dupe pointer */
                
        HASH_FIND(hh, dupe_short, data, UAT_LEN_DL_SHORT, dp);

        if (dp) {

                return 1;

        } else {
                dp = malloc(sizeof(dupe_dl_short_t));

                if (dp) {
                        dp->ts = ustime();
                        memcpy(dp->data, data, UAT_LEN_DL_SHORT);
                        HASH_ADD(hh, dupe_short, data, UAT_LEN_DL_SHORT, dp);
                } else {
                        qabort("dupe_check_dl_short(): malloc() failed - out of memory\n");
                }
 
                return 0;
        }
}


/*
 * dupe_check_dl_long() - duplicate message checking for dlownlink long messages
 */
int dupe_check_dl_long(uint8_t *data)
{
        dupe_dl_long_t *dp;				/* dupe pointer */
                
        HASH_FIND(hh, dupe_long, data, UAT_LEN_DL_LONG, dp);

        if (dp) {

                return 1;

        } else {
                dp = malloc(sizeof(dupe_dl_long_t));

                if (dp) {
                        dp->ts = ustime();
                        memcpy(dp->data, data, UAT_LEN_DL_LONG);
                        HASH_ADD(hh, dupe_long, data, UAT_LEN_DL_LONG, dp);
                } else {
                        qabort("dupe_check_dl_long(): malloc() failed - out of memory\n");
                }
 
                return 0;
        }
}



/*
 * clean_dl_short() - clean the downlink short messages
 */
static int clean_dl_short(uint64_t now)
{
        dupe_dl_short_t *dp, *tmp;
        
        int count = 0;
        
        HASH_ITER(hh, dupe_short, dp, tmp) {        		/* delete-safe itteration */
        
                uint64_t age = now - dp->ts;			/* age of message */
        
                if (age > DUPE_MAX_AGE) {			/* too old then delete it */
                        HASH_DEL(dupe_short, dp);
                        free(dp);
                        ++count;
                }
        }

        return count;
}


/*
 * clean_dl_long() - clean the downlink long messages
 */
static int clean_dl_long(uint64_t now)
{
        dupe_dl_long_t *dp, *tmp;
        
        int count = 0;
        
        HASH_ITER(hh, dupe_long, dp, tmp) {        		/* delete-safe itteration */
        
                uint64_t age = now - dp->ts;			/* age of message */
        
                if (age > DUPE_MAX_AGE) {			/* too old then delete it */
                        HASH_DEL(dupe_long, dp);
                        free(dp);
                        ++count;
                }
        }
        
        return count;
}


/*
 * dupe_clean() - clean the duplicate queues
 *
 * Called at 10Hz from the house keeping timer
 */
int dupe_clean(void)
{
        uint64_t now = ustime();
        int count_dl_short, count_dl_long, count;
        
        count_dl_short = clean_dl_short(now);
        count_dl_long = clean_dl_long(now);

        count = count_dl_short + count_dl_long;
        
        if (debug > 2 && count)
                printf("dupe_clean(): deleted %d DL-Short and %d DL-Long messages\n", count_dl_short, count_dl_long);

        return count;
}

