import cv2

def classify(region):
    avg = region.mean(axis=(0, 1))
    blue, green, red = avg[0], avg[1], avg[2]
    if green > red:
        return "NOT MULCHED"
    else:
        return "MULCHED"

def decide(grid):
    # Look at bottom row only (index 2)
    bottom = grid[2]
    left   = bottom[0]
    middle = bottom[1]
    right  = bottom[2]

    not_mulched_count = [left, middle, right].count("NOT MULCHED")

    if not_mulched_count == 0:
        return "STOP - AREA DONE"
    elif left == "NOT MULCHED" and right != "NOT MULCHED":
        return "TURN LEFT"
    elif right == "NOT MULCHED" and left != "NOT MULCHED":
        return "TURN RIGHT"
    else:
        return "GO FORWARD"

cap = cv2.VideoCapture(1)

GRID_ROWS = 3
GRID_COLS = 3

while True:
    ret, frame = cap.read()
    if not ret:
        break

    height, width = frame.shape[:2]
    cell_h = height // GRID_ROWS
    cell_w = width // GRID_COLS

    grid = []
    for row in range(GRID_ROWS):
        grid_row = []
        for col in range(GRID_COLS):
            y1 = row * cell_h
            y2 = y1 + cell_h
            x1 = col * cell_w
            x2 = x1 + cell_w

            region = frame[y1:y2, x1:x2]
            result = classify(region)
            grid_row.append(result)

            color = (0, 200, 0) if result == "NOT MULCHED" else (0, 0, 255)
            cv2.rectangle(frame, (x1, y1), (x2, y2), color, 2)
            cv2.putText(frame, result, (x1 + 5, y1 + 30),
                        cv2.FONT_HERSHEY_SIMPLEX, 0.5, color, 1)
        grid.append(grid_row)

    decision = decide(grid)
    cv2.putText(frame, decision, (10, height - 20),
                cv2.FONT_HERSHEY_SIMPLEX, 1.2, (255, 255, 0), 3)

    cv2.imshow("RootBot Autonomy", frame)
    if cv2.waitKey(1) & 0xFF == ord('q'):
        break

cap.release()
cv2.destroyAllWindows()