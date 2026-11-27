import cv2
import serial
import time

def classify(region):
    avg = region.mean(axis=(0, 1))
    blue, green, red = avg[0], avg[1], avg[2]
    if green > red:
        return "NOT MULCHED"
    else:
        return "MULCHED"

def get_bottom_row(frame):
    height, width = frame.shape[:2]
    cell_h = height // 3
    cell_w = width // 3
    bottom_row = []
    for col in range(3):
        x1 = col * cell_w
        x2 = x1 + cell_w
        y1 = 2 * cell_h
        y2 = height
        region = frame[y1:y2, x1:x2]
        bottom_row.append(classify(region))
    return bottom_row

last_command = ""

def send(arduino, command):
    global last_command
    if command == last_command:
        return
    last_command = command
    print("Sending:", command)
    if arduino:
        arduino.write((command + "\n").encode())
    time.sleep(0.1)
    
def turn_180(arduino):
    print("Turning 180...")
    send(arduino, "RIGHT")
    time.sleep(2)
    send(arduino, "STOP")
    time.sleep(0.5)

try:
    arduino = serial.Serial("COM3", 9600, timeout=1)
    time.sleep(2)
    print("Connected to Arduino")
except:
    arduino = None
    print("No Arduino — display only mode")

cap = cv2.VideoCapture(1)

print("Starting mow pattern...")

while True:
    ret, frame = cap.read()
    if not ret:
        break

    bottom = get_bottom_row(frame)
    not_mulched_count = bottom.count("NOT MULCHED")

    # Draw bottom row on screen
    height, width = frame.shape[:2]
    cell_w = width // 3
    cell_h = height // 3
    for col in range(3):
        x1 = col * cell_w
        x2 = x1 + cell_w
        y1 = 2 * cell_h
        color = (0, 200, 0) if bottom[col] == "NOT MULCHED" else (0, 0, 255)
        cv2.rectangle(frame, (x1, y1), (x2, height), color, 2)
        cv2.putText(frame, bottom[col], (x1 + 5, y1 + 30),
                    cv2.FONT_HERSHEY_SIMPLEX, 0.4, color, 1)

    if not_mulched_count > 0:
        # Still work to do — go forward
        send(arduino, "FORWARD")
        status = "MOWING"
    else:
        # Row is done — turn around
        send(arduino, "STOP")
        status = "TURNING"
        turn_180(arduino)

    cv2.putText(frame, status, (10, height - 20),
                cv2.FONT_HERSHEY_SIMPLEX, 1.2, (255, 255, 0), 3)

    cv2.imshow("RootBot Mow Pattern", frame)
    if cv2.waitKey(1) & 0xFF == ord('q'):
        break

cap.release()
if arduino:
    arduino.close()
cv2.destroyAllWindows()