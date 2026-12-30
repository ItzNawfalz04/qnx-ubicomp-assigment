# Ubiquitous Computing Assignment Details

**SCSE3143 - UBIQUITOUS COMPUTING (SECTION 04)**   

**Lecturer:** PROF. TS. DR DAYANG NORHAYATI BTE. ABANG JAWAWI  

Group Members (Group APASEH):  
1. MUHAMMAD NAWFAL BIN MOHD SHAIFUDDIN (A25CS0109)  
2. MUHAMMAD MIRZA HASIF BIN MOHD FAHMI (A25CS0108)   
3. MUHAMMAD FARIHIN BIN SALEH (A25CS0102)   

# QNX Ubiquitous Computing Assignment

A real-time, distributed Ubiquitous Computing (UbiComp) system built on **QNX Neutrino RTOS**. This project demonstrates secure Inter-Process Communication (IPC), deterministic sensor/actuator control, remote telemetry streaming, and host-side visualization.

## 📁 Repository Structure

```text
qnx-ubicomp-assignment/
├── bin/                        # Compiled QNX executables (generated via Makefile)
│   ├── ipc_security_broker     # Central message-passing & access control broker
│   ├── sensor_actuator         # Hardware/simulated sensor polling & actuation node
│   └── telemetry_client        # Network client forwarding RTOS data to the host
├── include/
│   └── common.h                # Shared IPC message structures, pulse codes, and constants
├── src/
│   ├── ipc_security_broker.c   # Broker implementation (QNX MsgReceive/MsgReply)
│   ├── sensor_actuator.c       # Real-time periodic sensor/actuator task
│   └── telemetry_client.c      # Telemetry transmission logic
├── host_dashboard.py           # Python dashboard for real-time host visualization
├── Makefile                    # Cross-compilation build script (qcc)
└── qnx_resolution.kev          # QNX System Profiler kernel trace log
```

## 🏗️ System Architecture

1. **Sensor & Actuator Node (`sensor_actuator`):** Periodically samples environmental data and executes actuation commands within deterministic real-time constraints.
2. **IPC Security Broker (`ipc_security_broker`):** Acts as a secure intermediary using QNX native synchronous message passing (`MsgSend`/`MsgReceive`/`MsgReply`), validating client permissions before routing sensor data or actuator triggers.
3. **Telemetry Client (`telemetry_client`):** Queries the broker for authorized state updates and streams telemetry packets over TCP/UDP to the external host machine.
4. **Host Dashboard (`host_dashboard.py`):** Runs on the development host to parse incoming telemetry and visualize real-time system metrics and alerts.
5. **Kernel Trace (`qnx_resolution.kev`):** Captured via `tracelogger` and analyzed in the QNX Momentics System Profiler to verify thread scheduling, priority inheritance, and timing resolution.   

## 📊 Kernel Profiling & Verification
To inspect system timing and IPC latency, open `qnx_resolution.kev` in **QNX Momentics IDE** (`File > Import > QNX > QNX System Profiler Trace`). This trace demonstrates deterministic thread execution and verifies that priority inversion is avoided during IPC transactions.
