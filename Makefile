CC = qcc
CFLAGS = -Vgcc_ntox86_64 -Wall -O2 -Iinclude

all: bin/ipc_security_broker bin/sensor_actuator bin/telemetry_client

bin/ipc_security_broker: src/ipc_security_broker.c include/common.h
	@mkdir -p bin
	$(CC) $(CFLAGS) src/ipc_security_broker.c -o bin/ipc_security_broker

bin/sensor_actuator: src/sensor_actuator.c include/common.h
	@mkdir -p bin
	$(CC) $(CFLAGS) src/sensor_actuator.c -o bin/sensor_actuator

bin/telemetry_client: src/telemetry_client.c include/common.h
	@mkdir -p bin
	$(CC) $(CFLAGS) src/telemetry_client.c -o bin/telemetry_client -lsocket

clean:
	rm -rf bin