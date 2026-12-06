#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <sys/neutrino.h>
#include <sys/dispatch.h>
#include "common.h"

int main(void) {
    name_attach_t *attach = name_attach(NULL, BROKER_ATTACH_NAME, 0);
    if (attach == NULL) {
        perror("name_attach failed");
        return EXIT_FAILURE;
    }

    printf("[Broker PID %d] QNX IPC & Security Gateway online at '/dev/name/local/%s'\n",
           getpid(), BROKER_ATTACH_NAME);
    fflush(stdout);

    uint32_t accepted = 0, rejected = 0;
    SensorFrame latest = {0};

    while (1) {
        BrokerMsg msg;
        int rcvid = MsgReceive(attach->chid, &msg, sizeof(msg), NULL);
        if (rcvid == -1) {
            perror("MsgReceive");
            continue;
        }

        /* Handle asynchronous system pulses (e.g., client disconnect) */
        if (rcvid == 0) {
            if (msg.pulse.code == _PULSE_CODE_DISCONNECT) {
                ConnectDetach(msg.pulse.scoid);
                printf("[Broker] Client disconnected cleanly (_PULSE_CODE_DISCONNECT)\n");
                fflush(stdout);
            }
            continue;
        }

        BrokerReply reply;
        memset(&reply, 0, sizeof(reply));

        if (msg.type == MSG_TYPE_TELEMETRY) {
            uint32_t expected_csum = compute_checksum(&msg.frame, SECURITY_TOKEN);
            if (msg.auth_token != SECURITY_TOKEN || msg.checksum != expected_csum) {
                rejected++;
                reply.status = -1;
                printf("[Broker SECURITY ALERT] Rejected tampered/unauthorized packet (seq=%u)\n",
                       msg.frame.seq_id);
                fflush(stdout);
            } else {
                accepted++;
                latest = msg.frame;
                reply.status = 0;
            }
        } else if (msg.type == MSG_TYPE_QUERY) {
            reply.status = 0;
        }

        reply.accepted_count = accepted;
        reply.rejected_count = rejected;
        reply.latest_frame   = latest;

        MsgReply(rcvid, EOK, &reply, sizeof(reply));
    }

    name_detach(attach, 0);
    return EXIT_SUCCESS;
}