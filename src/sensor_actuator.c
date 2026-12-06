#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <pthread.h>
#include <sched.h>
#include <time.h>
#include <sys/neutrino.h>
#include <sys/dispatch.h>
#include "common.h"

#define RING_SIZE    8
#define TOTAL_CYCLES 120   /* 120 cycles * 50 ms = 6 seconds per run */

static SensorFrame ring_buffer[RING_SIZE];
static int write_idx = 0;
static int read_idx  = 0;

static pthread_mutex_t buffer_mutex;
static pthread_cond_t  emergency_cond = PTHREAD_COND_INITIALIZER;
static int emergency_pending = 0;
static uint64_t emergency_trigger_ns = 0;
static volatile uint32_t sensor_heartbeat = 0;
static volatile int stress_burst_pending = 0;
static volatile int system_running = 1;
static int qnx_mode = 1;   /* 0 = baseline (hazards enabled), 1 = qnx (resolved) */

/* Performance & Integrity Metrics */
static uint32_t race_corruptions = 0;
static uint32_t emergency_events = 0;
static uint32_t deadline_misses  = 0;
static double   max_response_ms  = 0.0;
static double   sum_response_ms  = 0.0;

static uint64_t now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

static void busy_work_us(uint64_t duration_us) {
    uint64_t start = now_ns();
    uint64_t target = duration_us * 1000ULL;
    while ((now_ns() - start) < target) {
        /* Deterministic CPU load */
    }
}

/* Pin threads to CPU Core 0 for deterministic SCHED_FIFO preemption */
static void pin_to_core0(void) {
    ThreadCtl(_NTO_TCTL_RUNMASK, (void *)(uintptr_t)0x1);
}

/* Member 2: Hard Real-Time Actuator & Safety Lead (Priority 30, Deadline 10 ms) */
static void *actuator_thread(void *arg) {
    (void)arg;
    pin_to_core0();
    uint32_t last_seen_hb = 0;

    while (system_running) {
        pthread_mutex_lock(&buffer_mutex);
        while (!emergency_pending && system_running) {
            pthread_cond_wait(&emergency_cond, &buffer_mutex);
        }
        if (!system_running) {
            pthread_mutex_unlock(&buffer_mutex);
            break;
        }

        uint64_t start_exec = now_ns();
        int latest_slot = (write_idx + RING_SIZE - 1) % RING_SIZE;
        SensorFrame latest = ring_buffer[latest_slot];
        emergency_pending = 0;

        /* Watchdog liveness check verifying sensor producer progression */
        uint32_t current_hb = sensor_heartbeat;
        int watchdog_ok = (current_hb > last_seen_hb);
        last_seen_hb = current_hb;

        /* Simulate HVAC/ventilation emergency actuation (0.4 ms WCET) */
        busy_work_us(400);
        uint64_t end_exec = now_ns();
        pthread_mutex_unlock(&buffer_mutex);

        double response_ms = (double)(end_exec - emergency_trigger_ns) / 1e6;
        double wcet_ms     = (double)(end_exec - start_exec) / 1e6;

        emergency_events++;
        sum_response_ms += response_ms;
        if (response_ms > max_response_ms) max_response_ms = response_ms;

        if (response_ms > ACTUATOR_DEADLINE_MS) {
            deadline_misses++;
            printf("[ACTUATOR P=30] DEADLINE MISSED! Resp=%.2f ms (>%d ms) | CO2=%.0f Pwr=%.2fkW | WDT=%s\n",
                   response_ms, ACTUATOR_DEADLINE_MS, latest.co2_ppm, latest.hvac_power_kw,
                   watchdog_ok ? "ALIVE" : "STALE");
        } else {
            printf("[ACTUATOR P=30] Action OK | Resp=%.2f ms (WCET=%.2f ms) | CO2=%.0f Pwr=%.2fkW | WDT=%s\n",
                   response_ms, wcet_ms, latest.co2_ppm, latest.hvac_power_kw,
                   watchdog_ok ? "ALIVE" : "STALE");
        }
        fflush(stdout);
    }
    return NULL;
}

/* Member 1: Periodic Edge Sensor & Context-Awareness Lead (Priority 25, Period 50 ms) */
static void *sensor_thread(void *arg) {
    (void)arg;
    pin_to_core0();

    int chid = ChannelCreate(0);
    int coid = ConnectAttach(0, 0, chid, _NTO_SIDE_CHANNEL, 0);

    struct sigevent event;
    SIGEV_PULSE_INIT(&event, coid, PRIO_SENSOR, PULSE_SENSOR_TICK, 0);

    timer_t timer_id;
    timer_create(CLOCK_MONOTONIC, &event, &timer_id);

    struct itimerspec its;
    its.it_value.tv_sec = 0;
    its.it_value.tv_nsec = SENSOR_PERIOD_MS * 1000000L;
    its.it_interval.tv_sec = 0;
    its.it_interval.tv_nsec = SENSOR_PERIOD_MS * 1000000L;
    timer_settime(timer_id, 0, &its, NULL);

    struct _pulse pulse;
    for (uint32_t seq = 1; seq <= TOTAL_CYCLES && system_running; seq++) {
        MsgReceivePulse(chid, &pulse, sizeof(pulse), NULL);

        /* Every 15th cycle, simulate an indoor CO2 / HVAC power spike */
        int spike = (seq % 15 == 0);
        double temp  = spike ? 29.5 : 23.5 + (seq % 5) * 0.2;
        double co2   = spike ? 1280.0 : 620.0 + (seq % 10) * 15.0;
        double power = spike ? 4.35 : 1.80 + (seq % 4) * 0.15;

        if (qnx_mode) {
            pthread_mutex_lock(&buffer_mutex);
        }

        /* Ring buffer producer write */
        ring_buffer[write_idx].seq_id         = seq;
        ring_buffer[write_idx].temperature_c  = temp;
        ring_buffer[write_idx].co2_ppm        = co2;
        ring_buffer[write_idx].hvac_power_kw  = power;
        ring_buffer[write_idx].emergency_flag = spike;
        ring_buffer[write_idx].timestamp_ns   = now_ns();
        ring_buffer[write_idx].verify_id      = seq;
        write_idx = (write_idx + 1) % RING_SIZE;
        sensor_heartbeat++;

        if (spike) {
            stress_burst_pending = 1;
            emergency_trigger_ns = now_ns();
            emergency_pending = 1;
            pthread_cond_signal(&emergency_cond);
        }

        if (qnx_mode) {
            pthread_mutex_unlock(&buffer_mutex);
        }
    }

    system_running = 0;
    pthread_mutex_lock(&buffer_mutex);
    pthread_cond_broadcast(&emergency_cond);
    pthread_mutex_unlock(&buffer_mutex);

    timer_delete(timer_id);
    ConnectDetach(coid);
    ChannelDestroy(chid);
    return NULL;
}

/* Low-Priority Telemetry Logger Thread (Priority 10) -> Sends IPC to Broker */
static void *telemetry_logger_thread(void *arg) {
    (void)arg;
    pin_to_core0();

    int broker_coid = name_open(BROKER_ATTACH_NAME, 0);
    if (broker_coid == -1) {
        printf("[Telemetry P=10] Warning: Broker not running; continuing local test.\n");
    }

    while (system_running) {
        pthread_mutex_lock(&buffer_mutex);

        int slot = read_idx;
        SensorFrame snap;
        snap.seq_id        = ring_buffer[slot].seq_id;
        snap.temperature_c = ring_buffer[slot].temperature_c;
        snap.co2_ppm       = ring_buffer[slot].co2_ppm;

        /* Hold shared ring-buffer lock for 4.0 ms during serialization */
        busy_work_us(4000);

        snap.hvac_power_kw = ring_buffer[slot].hvac_power_kw;
        snap.verify_id     = ring_buffer[slot].verify_id;
        read_idx = (read_idx + 1) % RING_SIZE;

        pthread_mutex_unlock(&buffer_mutex);

        if (snap.seq_id != snap.verify_id && snap.seq_id > 0) {
            race_corruptions++;
            printf("[RACE CONDITION] Torn ring-buffer slot %d! seq_id=%u != verify_id=%u\n",
                   slot, snap.seq_id, snap.verify_id);
            fflush(stdout);
        }

        if (broker_coid != -1 && snap.seq_id > 0) {
            BrokerMsg msg;
            BrokerReply reply;
            memset(&msg, 0, sizeof(msg));
            msg.type       = MSG_TYPE_TELEMETRY;
            msg.auth_token = SECURITY_TOKEN;
            msg.frame      = snap;
            msg.checksum   = compute_checksum(&snap, SECURITY_TOKEN);
            MsgSend(broker_coid, &msg, sizeof(msg), &reply, sizeof(reply));
        }

        usleep(200);
    }

    if (broker_coid != -1) {
        name_close(broker_coid);
    }
    return NULL;
}

/* Member 4: Medium-Priority Context-Reasoning / Fault-Injection Thread (Priority 20) */
static void *context_stress_thread(void *arg) {
    (void)arg;
    pin_to_core0();

    while (system_running) {
        if (stress_burst_pending) {
            stress_burst_pending = 0;
            /* Heavy AI/context-reasoning CPU burst (14 ms) */
            busy_work_us(14000);
        }
        usleep(200);
    }
    return NULL;
}

static void start_rt_thread(pthread_t *tid, void *(*fn)(void *), int priority) {
    pthread_attr_t attr;
    struct sched_param param;
    pthread_attr_init(&attr);
    pthread_attr_setinheritsched(&attr, PTHREAD_EXPLICIT_SCHED);
    pthread_attr_setschedpolicy(&attr, SCHED_FIFO);
    param.sched_priority = priority;
    pthread_attr_setschedparam(&attr, &param);
    pthread_create(tid, &attr, fn, NULL);
    pthread_attr_destroy(&attr);
}

int main(int argc, char *argv[]) {
    pin_to_core0();

    if (argc > 1 && strcmp(argv[1], "baseline") == 0) {
        qnx_mode = 0;
    } else {
        qnx_mode = 1;
    }

    pthread_mutexattr_t mattr;
    pthread_mutexattr_init(&mattr);
    if (qnx_mode) {
        pthread_mutexattr_setprotocol(&mattr, PTHREAD_PRIO_INHERIT);
    } else {
        pthread_mutexattr_setprotocol(&mattr, PTHREAD_PRIO_NONE);
    }
    pthread_mutex_init(&buffer_mutex, &mattr);
    pthread_mutexattr_destroy(&mattr);

    printf("=================================================================\n");
    printf(" QNX RTOS Smart-Home SIL Simulation | Mode: %s\n",
           qnx_mode ? "QNX RESOLUTION (Ring Mutex + PTHREAD_PRIO_INHERIT)"
                    : "BASELINE (Unprotected Ring Write + PRIO_NONE)");
    printf("=================================================================\n");
    fflush(stdout);

    pthread_t t_act, t_sens, t_telem, t_stress;
    start_rt_thread(&t_act,    actuator_thread,         PRIO_ACTUATOR);
    start_rt_thread(&t_sens,   sensor_thread,           PRIO_SENSOR);
    start_rt_thread(&t_stress, context_stress_thread,   PRIO_CONTEXT_STRESS);
    start_rt_thread(&t_telem,  telemetry_logger_thread, PRIO_TELEMETRY);

    pthread_join(t_sens, NULL);
    pthread_join(t_act, NULL);
    pthread_join(t_telem, NULL);
    pthread_join(t_stress, NULL);

    double avg_ms = (emergency_events > 0) ? (sum_response_ms / emergency_events) : 0.0;
    printf("\n================ SIL TIMING & INTEGRITY SUMMARY ================\n");
    printf("Mode                      : %s\n", qnx_mode ? "QNX RESOLUTION" : "BASELINE");
    printf("Race Condition Corruptions: %u\n", race_corruptions);
    printf("Emergency Events Handled  : %u\n", emergency_events);
    printf("Actuator Avg Response     : %.2f ms\n", avg_ms);
    printf("Actuator Max (WCET) Resp  : %.2f ms (Deadline = %d ms)\n", max_response_ms, ACTUATOR_DEADLINE_MS);
    printf("Hard Deadline Misses      : %u\n", deadline_misses);
    printf("=================================================================\n");
    fflush(stdout);

    pthread_mutex_destroy(&buffer_mutex);
    return EXIT_SUCCESS;
}