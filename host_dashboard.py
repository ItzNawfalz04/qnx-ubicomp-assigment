import json
import socket

sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
sock.bind(("0.0.0.0", 5005))
print("=== Smart-Home SDG 7 & SDG 11 Context Analytics Bridge (UDP :5005) ===")

while True:
    data, addr = sock.recvfrom(1024)
    pkt = json.loads(data.decode())
    co2 = pkt["co2_ppm"]
    pwr = pkt["power_kw"]

    if co2 > 1000 or pwr > 3.5:
        advisory = "ALERT [SDG-11/7]: High CO2/Load -> Max Ventilation + HVAC Load Shedding Active"
    else:
        advisory = "OPTIMAL [SDG-11/7]: Air Quality Safe & Eco-HVAC Mode"

    print(
        f"[Seq {pkt['seq']:03d}] Temp={pkt['temp_c']}C | CO2={co2:.0f}ppm | "
        f"Power={pwr:.2f}kW | Valid={pkt['accepted']} Rejected={pkt['rejected']} -> {advisory}"
    )