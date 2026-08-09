/*
 * uat.c -- UAT protocol using dump978
 * Author: Michael J. Tubby B.Sc. MIET  mike@tubby.org
 *
 * Implement the UAT raw protocol connection
 
 * Make a TCP/IP connection to a source of the BEAST protocol on 
 * TCP/localhost.30005 as provided by Readsb and Dump1090 or from a
 * read or virtual serial port for Mode-S-Beast hardware.
 *
 * Parse frames de-escaping them and look for Extended Sequitter
 * (message type 0x33) which is MLAT + RSSI + 14-byrtes of data and pass
 * these up to radar_send() for forwarding to the aggregator.
 *
 */

#include <sys/socket.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <netdb.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <stdint.h>
#include <errno.h>
#include <arpa/inet.h>
#include <sys/time.h>
#include <errno.h>

#include "radar978.h"
#include "defs.h"
#include "uat.h"
#include "telemetry.h"
#include "hex.h"
#include "qerror.h"


#if 0
#define DEBUG_BEAST
#endif


#define UAT_BUFFER_SIZE    4096
#define UAT_RECORD_SIZE    1024

/*
 * external variables
 */
extern int debug;


/*
 * global variables
 */
int uat_fd = 0;


/*
 * local variables
 */
static uint16_t pps = 0;
static enum uat_state state;
static char hostname[HOSTNAME_LEN+1];
static uint16_t port;
static struct sockaddr_in saddr;
static int retry_count;
static int obs_count = 0;
static char uat_buffer[UAT_BUFFER_SIZE];
static size_t uat_buffer_used;




/*
 * chgstate() - change connection state with optional debugging
 */
static void chgstate(enum uat_state new)
{
#ifdef DEBUG_BEAST
        if (debug > 4)
                printf("chgstate(): %d -> %d\n", state, new);
#endif
        state = new;
}


/*
 * Parse the dump978 timestamp:
 *
 *     t=seconds.milliseconds
 *
 * into milliseconds since the Unix epoch.
 */
static int parse_timestamp(char *s, uint64_t *timestamp)
{
    char *p;
    char *end;
    uint64_t seconds;
    uint64_t milliseconds = 0;
    int digits = 0;

    errno = 0;
    seconds = strtoull(s, &end, 10);

    if (errno != 0 || end == s)
        return -1;

    p = end;

    if (*p == '.') {
        p++;

        while (*p >= '0' && *p <= '9' && digits < 3) {
            milliseconds = milliseconds * 10 + (*p - '0');
            p++;
            digits++;
        }

        /*
         * Scale fractional values if fewer than three digits
         * were supplied:
         *
         *     .1   -> 100 ms
         *     .12  -> 120 ms
         *     .123 -> 123 ms
         */
        while (digits < 3) {
            milliseconds *= 10;
            digits++;
        }

        /*
         * More than three fractional digits are not expected.
         */
        if (*p >= '0' && *p <= '9')
            return -1;
    }

    if (*p != '\0')
        return -1;

    *timestamp = seconds * 1000 + milliseconds;

    return 0;
}


/*
 * Parse RSSI, retaining one decimal place.
 *
 * Examples:
 *
 *     -17.4 -> -174
 *     -21.0 -> -210
 *     -9    ->  -90
 */
static int parse_rssi(char *s, int16_t *rssi_x10)
{
    char *p;
    char *end;
    long whole;
    long fraction = 0;
    int negative;

    negative = (*s == '-');

    errno = 0;
    whole = strtol(s, &end, 10);

    if (errno != 0 || end == s)
        return -1;

    p = end;

    if (*p == '.') {
        p++;

        if (*p < '0' || *p > '9')
            return -1;

        fraction = *p - '0';
        p++;

        /*
         * dump978 RSSI has one decimal place. Do not silently
         * accept a different precision.
         */
        if (*p >= '0' && *p <= '9')
            return -1;
    }

    if (*p != '\0')
        return -1;

    /*
     * strtol() has already applied the sign to the whole part.
     */
    if (negative)
        whole = whole * 10 - fraction;
    else
        whole = whole * 10 + fraction;

    if (whole < INT16_MIN || whole > INT16_MAX)
        return -1;

    *rssi_x10 = (int16_t)whole;

    return 0;
}


/*
 * Parse one complete dump978 raw record.
 *
 * record is writable, NUL terminated, and does not include the
 * terminating newline.
 */
static void uat_record(char *record)
{
    uint8_t data[UAT_LEN_DL_LONG];
    uint64_t timestamp = 0;
    int16_t rssi_x10 = 0;
    uint8_t rs = 0;

    char *semicolon;
    char *metadata;
    char *field;
    char *saveptr;
    char *end;

    long value;
    int size;

    /*
     * Raw dump978 record types:
     *
     *     '-'   downlink
     *     '+'   uplink
     *     '!'   metadata
     *
     * We currently process downlinks only.
     */
    if (record[0] != '-')
        return;

    /*
     * Separate the hexadecimal UAT message from its metadata.
     *
     *     -HEXHEXHEX;rs=...;rssi=...;t=...;
     */
    semicolon = strchr(record + 1, ';');

    if (semicolon == NULL)
        return;

    *semicolon = '\0';
    metadata = semicolon + 1;

    /*
     * Convert the hexadecimal payload back to binary.
     */
    size = hex_parse(data, record + 1);

    if (size < 0)
        return;

    /*
     * A downlink must be either a Basic or Long UAT message.
     */
    if (size != UAT_LEN_DL_SHORT && size != UAT_LEN_DL_LONG)
        return;

    /*
     * Metadata fields are optional.
     *
     * In particular, dump978 normally omits rs= when no Reed-Solomon
     * corrections were required, so rs defaults to zero.
     *
     * Unknown metadata fields are deliberately ignored.
     */
    field = strtok_r(metadata, ";", &saveptr);

    while (field != NULL) {
        if (strncmp(field, "rs=", 3) == 0) {
            errno = 0;
            value = strtol(field + 3, &end, 10);

            if (errno != 0 || end == field + 3 || *end != '\0')
                return;

            if (value < 0 || value > UINT8_MAX)
                return;

            rs = (uint8_t)value;
        }

        else if (strncmp(field, "rssi=", 5) == 0) {
            if (parse_rssi(field + 5, &rssi_x10) < 0)
                return;
        }

        else if (strncmp(field, "t=", 2) == 0) {
            if (parse_timestamp(field + 2, &timestamp) < 0)
                return;
        }

        field = strtok_r(NULL, ";", &saveptr);
    }

    radar_process_uat(rssi_x10, rs, timestamp, data, size);
}


/*
 * Process data received from the dump978 TCP socket.
 *
 * TCP is a byte stream. A single read() may therefore contain part
 * of one record, exactly one record, several records, or arbitrary
 * combinations thereof.
 *
 * dump978 records are newline terminated, so complete records are
 * reconstructed here before being passed to uat_record().
 *
 * Returns:
 *
 *      0   success / no fatal error
 *     -1   connection closed or fatal read error
 */
int uat_read(void)
{
    ssize_t n;
    char *newline;
    size_t record_length;
    size_t consumed;

    /*
     * If the input buffer has filled without producing a complete
     * line then the input stream is malformed. Drop the accumulated
     * data and attempt to resynchronise.
     */
    if (uat_buffer_used == sizeof(uat_buffer))
        uat_buffer_used = 0;

    n = read(uat_fd, uat_buffer + uat_buffer_used, sizeof(uat_buffer) - uat_buffer_used);

    if (n == 0)
        return -1;

    if (n < 0) {
        if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)
            return 0;

        return -1;
    }

    uat_buffer_used += (size_t)n;

    /*
     * Process every complete record currently in the buffer.
     */
    while ((newline = memchr(uat_buffer, '\n', uat_buffer_used)) != NULL) {
        record_length = (size_t)(newline - uat_buffer);

        /*
         * Silently discard an implausibly long record.
         */
        if (record_length < UAT_RECORD_SIZE) {
            char record[UAT_RECORD_SIZE];

            memcpy(record, uat_buffer, record_length);
            record[record_length] = '\0';

            /*
             * dump978 normally uses LF, but tolerate CRLF.
             */
            if (record_length > 0 && record[record_length - 1] == '\r')
                record[record_length - 1] = '\0';

            uat_record(record);
        }

        /*
         * Remove this record, including its newline, from the
         * accumulation buffer.
         */
        consumed = record_length + 1;
        uat_buffer_used -= consumed;

        if (uat_buffer_used != 0)
            memmove(uat_buffer, newline + 1, uat_buffer_used);
    }

    return 0;
}


/*
 * uat_reset_connection() - reset the TCP connection after an error
 */
void uat_reset_connection(void)
{
        if (uat_fd) {
                close(uat_fd);
                uat_fd = 0;
        }

        if (debug)
                printf("uat_reset_connection(): BEAST connection reset... start retry timer...\n");
        
        retry_count = UAT_CONNECT_RETRY;

        chgstate(UAT_STATE_RETRY_WAIT);
}



/*
 * connect_socket() - attempt to make a TCP connection
 */
static int connect_socket(void)
{
        struct hostent *hostinfo;

        uat_fd = socket(AF_INET, SOCK_STREAM, 0);

        if (uat_fd < 0)
                qerror("connect_socket(): Could not create socket\n");

        memset(&saddr, 0, sizeof(saddr)); 
        saddr.sin_family = AF_INET;
        saddr.sin_port = htons(port);

        hostinfo = gethostbyname(hostname);

        if (hostinfo != NULL) {
        
                memcpy(&saddr.sin_addr.s_addr, hostinfo->h_addr, hostinfo->h_length);

                if (connect(uat_fd, (struct sockaddr *)&saddr, sizeof(saddr)) >= 0) {
                        ++telemetry.connect_success;
                        
                        if (debug)
                                printf("connect_socket(): Connected to BEAST source: %s:%d\n", inet_ntoa(saddr.sin_addr), port);

                        return uat_fd;
                } else {
                        ++telemetry.connect_fail;
                        
                        if (debug)
                                printf("connect_socket(): Connect to BEAST source: %s:%d failed %s (%d)\n", inet_ntoa(saddr.sin_addr), port, strerror(errno), errno);
                }
        }
        
        return 0;
}


#if 0
/*
 * uat_read() - called from main when poll() indicates that there's something
 * to be read from a Beast device (TCP or serial)
 */
void uat_read(void)
{
        int size;
        uint8_t buf[UAT_BUF_SIZE];
        
        /* data available or connection closed - do a read to find out which */
        size = read(uat_fd, buf, sizeof(buf));

        if (size > 0) {
                /* we have data - call uat common input handler to decode */
                process_input(buf, size);
                ++telemetry.socket_reads;

        } else if (size == 0) {
                /* size is zero -> EOF -> connection closed by peer */
                uat_reset_connection();
                ++telemetry.disconnect;
        } else {
                /* size is negative -> error on socket */
                uat_reset_connection();
                ++telemetry.socket_error;
        }
}
#endif




/*
 * uat_init() - initialise UAT connection
 */
void uat_init(char *addr, uint16_t prt)
{
        strncpy(hostname, addr, HOSTNAME_LEN);
        port = prt;
        chgstate(UAT_STATE_DISCONNECTED);
}


/*
 * uat_close() - shutdown UAT connection
 */
void uat_close(void)
{
        if (uat_fd > 0) {
                close(uat_fd);
                uat_fd = 0;
        }                
}


/*
 * uat_second() - house keeping
 */
void uat_second(void)
{
        switch (state) {

                case UAT_STATE_DISCONNECTED:
                         /* attempt to connect or reconnect to the UAT source */
                        if (connect_socket()) {
                                /* connect success */
                                chgstate(UAT_STATE_CONNECTED);
                                        
                                /* reset obs counter */
                                obs_count = UAT_OBS_COUNT;
                        } else {
                                /* connect failed */
                                uat_reset_connection();
                        }
                        break;

                case UAT_STATE_CONNECTED:
                        /* watch the obs counter */
                        if (obs_count) {
                                --obs_count;
                                
                                if (!obs_count) {
                                        /* no longer handling frames - reset */
                                        uat_reset_connection();
                                }                                        
                        }
                        break;

                case UAT_STATE_RETRY_WAIT:
                        /* count down and retry */                
                        if (retry_count) {
                                --retry_count;
                                if (!retry_count) {
                                        if (debug)
                                                printf("uat_second(): change state to allow re-connect\n");
                                        chgstate(UAT_STATE_DISCONNECTED);
                                }
                        }
                        break;
        }
        
        telemetry.packets_per_second = pps;
        pps = 0;
}


