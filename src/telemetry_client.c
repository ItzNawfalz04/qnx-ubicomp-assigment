#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/neutrino.h>
#include <sys/dispatch.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include "common.h"

int main(int argc, char *argv[]) {
    const char *host_ip = (argc > 1) ? argv[1] : "172.16.161.1";

    int coid = name_open(BROKER_ATTACH_NAME, 0);
    if (coid == -1) {
        perror("name_open failed (start ipc_security_broker first)");
        return EXIT_FAILURE;
    }

    int sock = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in dest;
    memset(&dest, 0, sizeof(dest));
    dest.sin_family = AF_INET;
    dest.sin_port = htons(5005);
    inet_pton(AF_INET, host_ip, &dest.sin_addr);

    /* Security Demonstration: Send 1 spoofed packet with wrong auth_token */
    BrokerMsg bad_msg;
    BrokerReply reply;
    memset(&bad_msg, 0, sizeof(bad_msg));
    bad_msg.type = MSG_TYPE_TELEMETRY;
    bad_msg.auth_token = 0xDEADBEEF; /* Invalid token */
    bad_msg.frame.seq_id = 999;
    MsgSend(coid, &bad_msg, sizeof(bad_msg), &reply, sizeof(reply));
    printf("[TelemetryClient] Sent spoofed packet -> Broker status=%d (Rejected=%u)\n",
           reply.status, reply.rejected_count);

    /* Stream validated telemetry JSON to Windows host */
    for (int i = 0; i < 15; i++) {
        BrokerMsg query;
        memset(&query, 0, sizeof(query));
        query.type = MSG_TYPE_QUERY;

        if (MsgSend(coid, &query, sizeof(query), &reply, sizeof(reply)) == 0) {
            char json[256];
            snprintf(json, sizeof(json),
                     "{\"seq\":%u,\"temp_c\":%.1f,\"co2_ppm\":%.0f,\"power_kw\":%.2f,\"accepted\":%u,\"rejected\":%u}",
                     reply.latest_frame.seq_id,
                     reply.latest_frame.temperature_c,
                     reply.latest_frame.co2_ppm,
                     reply.latest_frame.hvac_power_kw,
                     reply.accepted_count,
                     reply.rejected_count);

            sendto(sock, json, strlen(json), 0, (struct sockaddr *)&dest, sizeof(dest));
            printf("[TelemetryClient -> %s:5005] %s\n", host_ip, json);
            fflush(stdout);
        }
        usleep(400000);
    }

    close(sock);
    name_close(coid);
    return EXIT_SUCCESS;
}