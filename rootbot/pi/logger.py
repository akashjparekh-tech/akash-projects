import csv
import time
from datetime import datetime

# Each forward movement covers roughly 0.025 sq meters
# (25cm wide drum, moves about 10cm per second)
AREA_PER_SECOND = 0.025

log_file = open("coverage_log.csv", "w", newline="")
writer = csv.writer(log_file)
writer.writerow(["timestamp", "command", "duration_seconds", "area_covered_sqm", "total_area_sqm"])

total_area = 0
last_command = ""
last_time = time.time()

def log(command):
    global total_area, last_command, last_time

    now = time.time()
    duration = now - last_time

    # Only count area when moving forward
    if last_command == "FORWARD":
        area = duration * AREA_PER_SECOND
        total_area += area
    else:
        area = 0

    writer.writerow([
        datetime.now().strftime("%H:%M:%S"),
        last_command,
        round(duration, 2),
        round(area, 4),
        round(total_area, 4)
    ])
    log_file.flush()

    last_command = command
    last_time = now

    print(f"Command: {command} | Total area covered: {round(total_area, 2)} sq m")

# Test it
print("Testing logger...")
log("FORWARD")
time.sleep(2)
log("FORWARD")
time.sleep(3)
log("STOP")
time.sleep(1)
log("RIGHT")
time.sleep(2)
log("FORWARD")
time.sleep(2)
log("STOP")

log_file.close()
print("Done! Check coverage_log.csv")