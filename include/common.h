#ifndef COMMON_H
#define COMMON_H

#include <stdint.h>
#include <sys/iomsg.h>

#define BROKER_ATTACH_NAME "smart_home_broker"
#define SECURITY_TOKEN     0x5A3C96E1U

/* Message types for QNX Native Synchronous IPC */
#define MSG_TYPE_TELEMETRY (_IO_MAX + 1)
#define MSG_TYPE_QUERY     (_IO_MAX + 2)

/* QNX Pulse codes */
#define PULSE_SENSOR_TICK  (_PULSE_CODE_MINAVAIL + 1)

/* Real-Time Timing Constraints (Phase 1 Table: Ti, Ci, Di, Pi) */
#define SENSOR_PERIOD_MS       50    /* T1 = 50 ms periodic sampling */
#define ACTUATOR_DEADLINE_MS   10    /* D2 = 10 ms hard real-time deadline */

#define PRIO_ACTUATOR          30    /* P2 = 30 (Highest SCHED_FIFO) */
#define PRIO_SENSOR            25    /* P1 = 25 (Periodic Sensor Producer) */
#define PRIO_CONTEXT_STRESS    20    /* P4 = 20 (Medium-priority AI/Context load) */
#define PRIO_TELEMETRY         10    /* P3 = 10 (Low-priority IPC Logger) */

/* Smart-Home Thresholds (SDG 7 Energy & SDG 11 Air Quality) */
#define CO2_THRESHOLD_PPM      1000.0
#define POWER_THRESHOLD_KW     3.5

typedef struct {
    uint32_t seq_id;
    uint32_t verify_id;      /* Must match seq_id; mismatch proves Race Condition */
    double   temperature_c;
    double   co2_ppm;
    double   hvac_power_kw;
    int      emergency_flag;
    uint64_t timestamp_ns;
} SensorFrame;

typedef struct {
    struct _pulse pulse;
    uint16_t      type;
    uint32_t      auth_token;
    uint32_t      checksum;
    SensorFrame   frame;
} BrokerMsg;

typedef struct {
    int         status;      /* 0 = OK, -1 = SECURITY_REJECTED */
    uint32_t    accepted_count;
    uint32_t    rejected_count;
    SensorFrame latest_frame;
} BrokerReply;

static inline uint32_t compute_checksum(const SensorFrame *f, uint32_t token) {
    return token ^ f->seq_id ^ (uint32_t)(f->co2_ppm * 10.0) ^ (uint32_t)(f->hvac_power_kw * 100.0);
}

#endif