/*
 * radar978.c -- UAT 978MHz receiver feeder for the 1090MHz UK network
 * Author: Michael J. Tubby B.Sc. MIET  mike.tubby@1090mhz.uk / mike@tubby.org
 *
 *
 * ABSTRACT
 *
 * This 'radar978' feeder software runs as a daemon on your local system and and
 * connects to the 978MHz UAT service a device running dump978 using the local
 * RAW protocol.
 *
 * THIS CODE IS WORK IN PROGRESS AND INCOMPLETE
 *
 */

#include <sys/socket.h>
#include <sys/types.h>
#include <netinet/in.h>
#include <netdb.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <signal.h>
#include <pwd.h>
#include <grp.h>
#include <errno.h>
#include <arpa/inet.h> 
#include <sys/time.h>
#include <linux/socket.h>
#include <linux/ip.h>
#include <termios.h>
#include <sys/timerfd.h>
#include <sys/poll.h>

#include "radar978.h"
#include "banner.h"
#include "version.h"
#include "uat.h"
#include "udp.h"
#include "dupe.h"
#include "authtag.h"
#include "ustime.h"
#include "mstime.h"
#include "hex.h"
#include "stats.h"
#include "telemetry.h"
#include "qerror.h"


/*
 * global variables
 */
volatile int ending = 0;
int isdaemon = 0;
int protocol = 0;
int dosyslog = 0;
int dologfile = 0;
int dostats = 0;
int debug = 0;
int restart = 0;
int gotkey = 0;
int reset_udp = 0;
uint64_t key;
char hostname[HOSTNAME_LEN+1] = UDP_HOST;
char psk[PSK_LEN+1] = "secret";
char localaddress[HOSTNAME_LEN+1] = "127.0.0.1";
uint16_t port = DUMP978_RAW_PORT;
uint32_t seq = 1;
char username[USERNAME_LEN+1] = "nobody";
char groupname[GROUPNAME_LEN+1] = "nogroup";
int qos = 0;
int stats_interval = STATS_INTERVAL;
int telemetry_interval = TELEMETRY_INTERVAL;
uint32_t dupe_dl_short = 0;
uint32_t dupe_dl_long = 0;
uint32_t dupe_up_msg = 0;
uint32_t send_count = 0;
uint32_t byte_count = 0;
int num;


/*
 * cleanup() - the mess we've made
 */
void cleanup(void)
{
        /* close UAT connection */
        uat_close();

        /* close down UDP */
        udp_close();
}


/*
 * Signal handler
 */
void signal_handler(int signal)
{
        if (debug)
                printf("signal_handler(): called with signal=%d", signal);

        switch (signal) {
                case SIGHUP:
                        ++restart;
                        break;

                case SIGTERM:
                        ++ending;
                        break;

                case SIGINT:
                        ++ending;
                        break;
        }
}


/*
 * get_uid() - return the UID for a user by name or number by performing the
 * appropriate lookup in the /etc/password database, or return 0 for not found.
 */
uid_t get_uid(const char * name)
{
        struct passwd *pwd = (void *)0;
        int i = atoi(name);

        if (i) {
                pwd = getpwuid((uid_t)i);
        } else {
                pwd = getpwnam(name);
        }

        return (pwd) ? pwd->pw_uid : (uid_t)0;
}


/*
 * get_gid() - return the GID for a group by name or number by performing the
 * appropriate lookup in the /etc/group database, or return 0 for not found.
 */
gid_t get_gid(const char * group)
{
        struct group *grp = (void *)0;
        int i = atoi(group);

        if (i) {
                grp = getgrgid((gid_t)i);
        } else {
                grp = getgrnam(group);
        }

        return (grp) ? grp->gr_gid : (gid_t)0;
}


/*
 * send_message() - Send a message to the aggregator (wrapper)
 */
static void send_message(uint8_t *data, int size)
{
        if (data && size) {
                
                /* send to aggregator */
                udp_send(data, size);
                
                /* local stats */
                ++send_count;
                byte_count += size;
        }
}


/*
 * send_uat_dl_short() - send a downlink short message
 */
static void send_uat_dl_short(int8_t rssi, uint8_t rs, uint64_t ts, uint8_t *data)
{
        if (data) {
        	radar_dl_short_t buf;
        	radar_dl_short_t *bp = &buf;

        	bp->ver = RADAR_PROTOCOL_VERSION;				/* protocol version */
        	bp->type = RADAR_TYPE_DOWNLINK_SHORT;				/* message type */
                bp->key = key;							/* API key */
                bp->seq = seq++;						/* sequence number */
                bp->ts = ts ? ts : ustime();					/* timestamp uS */
                
                /* RF meta data */
                bp->rssi = rssi;
                bp->rs = rs;
                
                /* copy UAT data */
                memcpy(bp->data, data, UAT_LEN_DL_SHORT);
                
                /* add auth tag */
                authtag_sign(bp->atag, AUTHTAG_LEN, bp, sizeof(radar_dl_short_t)-AUTHTAG_LEN);
                
                /* send to aggregator */
                send_message((uint8_t *)bp, sizeof(radar_dl_short_t));				/* send message */

                /* stats for aggregator */
                ++stats.tx_dl_short;
                ++stats.tx_count;
                stats.tx_bytes += sizeof(radar_dl_short_t);
        }
}


void send_uat_dl_long(int8_t rssi, uint8_t rs, uint64_t ts, uint8_t *data)
{
        if (data) {
        	radar_dl_long_t buf;
        	radar_dl_long_t *bp = &buf;

        	/* create header */
        	bp->ver = RADAR_PROTOCOL_VERSION;				/* protocol version */
        	bp->type = RADAR_TYPE_DOWNLINK_SHORT;				/* message type */
                bp->key = key;							/* API key */
                bp->seq = seq++;						/* sequence number */
                bp->ts = ts ? ts: ustime();					/* timestamp uS */

                /* RF meta data */
                bp->rssi = rssi;
                bp->rs = rs;
                
                /* copy UAT data */
                memcpy(bp->data, data, UAT_LEN_DL_LONG);
                
                /* add auth tag */
                authtag_sign(bp->atag, AUTHTAG_LEN, bp, sizeof(radar_dl_long_t)-AUTHTAG_LEN);
                
                /* send to aggregator */
                send_message((uint8_t *)bp, sizeof(radar_dl_long_t));

                /* stats for aggregator */
                ++stats.tx_dl_long;
                ++stats.tx_count;
                stats.tx_bytes += sizeof(radar_dl_long_t);
        }
}


/*
 * send_keepalive() - send a keepalive message when there's been no other traffic in the last second
 */
static void send_keepalive(void)
{
        radar_keepalive_t buf;

        buf.ver = RADAR_PROTOCOL_VERSION;
        buf.type = RADAR_TYPE_KEEPALIVE;        
        buf.key = key;
        buf.seq = seq++;
        buf.ts = ustime();
        
        /* software version number */
        buf.ver_hi = VERSION_MAJOR;
        buf.ver_lo = VERSION_MINOR;
        buf.patch = VERSION_PATCH;
        
        /* add auth tag */
        authtag_sign(&buf.atag[0], AUTHTAG_LEN, &buf, sizeof(radar_keepalive_t) - AUTHTAG_LEN);
                
        /* send to aggregator */
        send_message((uint8_t *)&buf, sizeof(radar_keepalive_t));

        /* stats for aggregator */
        ++stats.tx_stats;
        ++stats.tx_count;
        stats.tx_bytes += sizeof(radar_keepalive_t);
}


/*
 * radar_send_stats() - send statistics about the radio channel
 */
void radar_send_stats(void)
{
        radar_stats_t buf;
        
        buf.ver = RADAR_PROTOCOL_VERSION;
        buf.type = RADAR_TYPE_STATS;
        buf.key = key;
        buf.seq = seq++;
        buf.ts = ustime();

        /* copy stats data */
        buf.stats = stats;
        
        /* add auth tag */
        authtag_sign(&buf.atag[0], AUTHTAG_LEN, &buf, sizeof(radar_stats_t) - AUTHTAG_LEN);
                
        /* send to aggregator */
        udp_send(&buf, sizeof(radar_stats_t));

        /* stats for aggregator */
        ++stats.tx_stats;
        ++stats.tx_count;
        stats.tx_bytes += sizeof(radar_stats_t);
                
        /* local stats */
        ++send_count;
        byte_count += sizeof(radar_stats_t);
}


/*
 * radar_send_telemetry() - send telemetry about the receiver station itself
 */
void radar_send_telemetry(void)
{
        radar_telemetry_t buf;
        
        buf.ver = RADAR_PROTOCOL_VERSION;
        buf.type = RADAR_TYPE_TELEMETRY;
        buf.key = key;
        buf.seq = seq++;
        buf.ts = ustime();
        
        buf.telemetry = telemetry;
        
        /* add auth tag */
        authtag_sign(&buf.atag[0], AUTHTAG_LEN, &buf, sizeof(radar_telemetry_t) - AUTHTAG_LEN);
                
        /* send to aggregator */
        udp_send(&buf, sizeof(radar_telemetry_t));

        /* stats for aggregator */
        ++stats.tx_telemetry;
        ++stats.tx_count;
        stats.tx_bytes += sizeof(radar_telemetry_t);
                
        /* local stats */
        ++send_count;
        byte_count += sizeof(radar_telemetry_t);
}


/*
 * radar_process_uat() - process a radar message from Dump978 Raw
 */
void radar_process_uat(int8_t rssi, uint8_t rs, uint64_t ts, uint8_t *data, int len)
{
        if (data) {							/* only valid data */
        
                if (len == UAT_LEN_DL_SHORT) {
                        int dupe = dupe_check_dl_short(data);
                        
                        if (dupe) {                
                                ++dupe_dl_short;
                                ++stats.dupe_dl_short;
                                ++stats.dupes;
                        } else {
                                send_uat_dl_short(rssi, rs, ts, data);
                        }
                
                } else if ( len == UAT_LEN_DL_LONG) {
                        int dupe = dupe_check_dl_long(data);
                        
                        if (dupe) {                
                                ++dupe_dl_long;
                                ++stats.dupe_dl_long;
                                ++stats.dupes;
                        } else {
                                send_uat_dl_long(rssi, rs, ts, data);
                        }
                
                } else {
                        printf("radar_process() - bad size: %d\n", len);                
                }
        }
}



/*
 * house_keeping() - called once per second from a timer
 */
static void house_keeping(void)
{
        /* clean duplicates */
        dupe_clean();
                        
        /* if we've sent no packets in the last second, send a keep alive */
        if (send_count == 0)
                send_keepalive();
                        
        /* restart UDP as a result of SIGHUP */
        if (restart) {
                udp_reset();
                restart = 0;
        }

        /* UAT housekeeping */
        uat_second();

        /* UDP housekeeping */
        udp_second();

        /* foreground stats */
        if (dostats) {
                printf("Packets forwarded: %3u   Not forwarded (dupes): %3u  Bytes per second: %5u\n", send_count, dupe_dl_short+dupe_dl_long, byte_count);
        }

        /* clear the per-second stats */                                
        send_count = dupe_dl_short = dupe_dl_long = byte_count = 0;
                                
        /* do radio stats and device telemetry */
        stats_second();
        telemetry_second();
}


/*
 * main program
 */
int main(int argc, char *argv[])
{
        int rc;
        int timer_fd = 0;
        uint8_t dummybuf[8];

        struct itimerspec spec_second = {		/* 1 second timer for housekeeping */
                { 1, 0 },
                { 1, 0 }
        };
      

        /*
         * catch signals
         */
        signal(SIGINT, signal_handler);
        signal(SIGTERM, signal_handler);
        signal(SIGHUP, signal_handler);

        
        /*
         * parse command line args
         */
        while ((rc = getopt(argc, argv, "k:p:r:l:h:u:g:s:t:q:S:P:i:n:mebBGfvdcyxh?")) >= 0) {
                switch (rc) {

                case 'k':
                        if (strlen(optarg) != APIKEY_LEN) {
                                qerror("radar: API key wrong length (should be %d characters)\n", APIKEY_LEN);
                        }
                        key = (uint64_t)strtoll(optarg, NULL, 16);
                        ++gotkey;
                        break;

                case 'p':
                        if (strlen(optarg) > PSK_LEN) {
                                qerror("radar: pass-phrase (PSK) too long (max %d chars)\n", PSK_LEN);
                        }
                        strncpy(psk, optarg, PSK_LEN);
                        break;

                case 'r':
                case 'l':
                        if (strlen(optarg) > HOSTNAME_LEN) {
                                qerror("radar: IP address of server too long\n");
                        }
                        strncpy(localaddress, optarg, HOSTNAME_LEN);
                        break;

                case 'h':
                        if (strlen(optarg) > HOSTNAME_LEN) {
                                qerror("radar: remote hostname too long\n");
                        }
                        strncpy(hostname, optarg, HOSTNAME_LEN);
                        break;

                case 'd':
                        isdaemon++;
                        break;
                        
                case 'f':
                        ++dostats;
                        break;

                case 'u':
                        strncpy(username, optarg, USERNAME_LEN);
                        break;

                case 'g':
                        strncpy(groupname, optarg, GROUPNAME_LEN);
                        break;
                
                case 'q':
                        qos = atoi(optarg);
                        if (qos > 63 || qos < 0)
                                qerror("radar: QoS value must in in range 0-63\n");
                        break;
                
                case 'x':
                        debug++;
                        break;

                case 'P':
                        port =(uint16_t)(atoi(optarg));
                        break;

                case 'v':
                        puts(banner());
                        exit(0);
                        break;

                case '?':
                        fputs(banner(), stdout);
                        printf("usage: radar [options]\n\n");
                        printf("  -k <key>           : sharing key (identity) of this receiver station\n");
                        printf("  -h <hostname>      : hostname of central aggregator\n");
                        printf("  -p <psk>           : pre-shared key for HMAC authentication (signing of messages)\n");
                        printf("  -l <ip addr>       : IP address of local dump1090/readsb server (default: 127.0.0.1)\n");
                        printf("  -P <port>          : TCP port number to connect to UAT Raw on (default: 30005)\n");
                        printf("  -d                 : run as daemon (detach from controlling tty)\n");
                        printf("  -f                 : run in forground and print stats once per second\n");
                        printf("  -u <uid|username>  : set the UID or username for the process\n");
                        printf("  -g <gid|group>     : set the GID or group name for the process\n");
                        printf("  -q <qos>           : set the DSCP/IP ToS quality of service\n");
                        printf("  -n <seconds>       : time before re-binding UDP socket source port (CGNAT work-around)\n");
                        printf("  -z                 : reset UDP sender after socket error\n");
                        printf("  -v                 : display version information and exit\n");
                        printf("  -x|xx|xxx          : set debug level\n");
                        printf("  -?                 : help (this output)\n");
                        printf("\n");
                        exit(0);
                        break;
                }
        }


        /*
         * check params and sanity
         */

        if (!gotkey || key == 0)
                qerror("radar: must specify your API key with -k <key>\n");

        if (isdaemon && debug)
                qerror("radar: cannot perform debug in background\n");
        
        if (isdaemon && dostats)
                qerror("radar: cannot output stats in background\n");

        
        /*
         * if process is root drop privs
         */
        if (getuid() == 0) {
                uid_t uid;
                gid_t gid;

                /*
                 * username is taken from the "-u <uid|user>" argument or program name and then converted to numeric UID
                 */
                uid = get_uid(username);

                /*
                 * group name is taken from the "-g <gid|group>" argument or from the fixed "nogroup" name and then converted to numeric GID
                 */
                gid = get_gid(groupname);

                /*
                 * drop to new group id - if it exists
                 *
                 * IMPORTANT: must drop group priv before dropping user priv - it doesn't work the other way round!
                 */
                if (gid) {
                        if (setgid(gid) == 0) {
                                ;
#if 0
                                if (!isdaemon)
                                        printf("radar: setgid(): set GID to %d\n", gid);
#endif
                        } else {
                                qerror("radar: setgid(): unable to drop group privileges to gid: %d - %s (%d)\n", gid, strerror(errno), errno);
                        }
                } else {
                        qerror("radar: setgid(): unable to drop group privileges to gid: %s - GID does not exist\n", groupname);
                }

                /*
                 * drop to new user id
                 */
                if (uid) {
                        if (setuid(uid) == 0) {
                                ;
#if 0
                                if (!isdaemon)
                                         printf("radar: setuid(): set UID to %d\n", uid);
#endif
                        } else {
                                qerror("radar: setuid(): Unable to drop user privileges to uid: %d - %s (%d)\n", uid, strerror(errno), errno);
                        }
                } else {
                        qerror("radar: setgid(): unable to drop group privileges to uid: %s - UID does not exist\n", username);
                }

                /*
                 * security check - should not be able to setuid() back to root!
                 */
                if (setuid(0) != -1)
                        qerror("radar: setuid(): Security failure - was able to setuid back to 'root'\n");
        }

        /*
         * initialise stats gathering (must do before starting beast connection)
         */
        stats_init(stats_interval);
        telemetry_init(telemetry_interval);

        /*
         * initialise authentication key
         */
        authtag_init(psk);

        /*
         * initialise the UDP sub-system
         */
        udp_init(hostname, qos);

        /*
         * run in background
         */
        if (isdaemon) {
                /* use the GNU method of detaching from the controlling tty */
                if (daemon(0, 0) < 0)
                        qerror("radar: error calling daemon(): %s (%d)\n", strerror(errno), errno);
        }

        /*
         * initialise UAT 978MHz
         */
        uat_init(localaddress, port);

        /*
         * start the housekeeping timer
         */
        timer_fd = timerfd_create(CLOCK_REALTIME,  0);

        if (!timer_fd)
                qerror("unable to create timer!");

        timerfd_settime(timer_fd, 0, &spec_second, NULL);


        /*
         * forward traffic ...
         */
        do {
                struct pollfd fds[2];
                int nfds = 1;
                int rc;
        
                /* watch house-keeping timer */
                fds[0].fd = timer_fd;
                fds[0].events = POLLIN;

                /* watch for input, hangups and errors from Beast connection, if active */
                if (uat_fd) {
                        fds[1].fd = uat_fd;
                        fds[1].events = POLLIN|POLLHUP|POLLERR;
                        ++nfds;
                }

                /*
                 * perform poll() for IO status and decode result:
                 *
                 *      >0 : one or more file descriptors has an event
                 *       0 : timeout waiting for event
                 *      <0 : an error occurred - consult errno for reason
                 *
                 */
again:
                rc = poll(fds, nfds, 250);

                if (rc > 0) {
                        /*
                         * poll() input available
                         */
                         
                        /* check house-keeping timer */
                        if (fds[0].revents & POLLIN) {
                                rc = read(timer_fd, dummybuf, 8);
                                
                                if (rc > 0) {
                                        house_keeping();
                                } else {
                                        /* should not get here */
                                        ;
                                }
                        }

                        /* check for beast data available and errors */
                        if (uat_fd) {
                                if (fds[1].revents & POLLIN) {
                                        uat_read();
                                } else if (fds[1].revents & POLLHUP || fds[1].revents & POLLERR) {
                                        uat_reset_connection();
                                }
                        }

                } else if (rc == 0) {
                        /*
                         * poll() timed out … nothing to do
                         */
#if 0
                        if (debug)
                                printf("Poll() timeout\n");
#endif
                        ;

                } else {
                        /*
                         * poll error - check errno
                         */
                         
                        /* if error was 'interupted system call' then carry on */
                        if (errno == EINTR) {
                                goto again;
                        } else {
                                /* anything else then error exit */
                                qerror("poll() error: %s (%d)\n", strerror(errno), errno);
                        }
                }

        } while (!ending);

        /*
         * clean up and finish
         */
        cleanup();
        exit(EXIT_SUCCESS);
}

