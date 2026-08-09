/*
 * uat.h -- header file for UAT 978MHz receiver interface
 * Author: Michael J. Tubby B.Sc. MIET  mike@tubby.org
 *
 */

#ifndef _UAT_H
#define _UAT_H

#include <stdint.h>

#define DUMP978_RAW_PORT	30978

#define UAT_TYPE_DOWNLINK	0
#define UAT_TYPE_UPLINK		1

#define UAT_LEN_DL_SHORT	18
#define UAT_LEN_DL_LONG		34
#define UAT_LEN_UL_MESSAGE	432


/*
 * enumerated list of connection states
 */
enum beast_state {
        BEAST_STATE_DISCONNECTED,                       /* disconnected state */
        BEAST_STATE_CONNECTED,                          /* connected and receiving data */
        BEAST_STATE_RETRY_WAIT                          /* waiting to reconnect */
};


/*
 * exported global variables
 */
extern int uat_fd;


/*
 * exported functions
 */
int uat_init(void);
void uat_run(void);
void uat_second(void);
void uat_close(void);
void uat_read(void);
void uat_reset_connection(void);

#endif
