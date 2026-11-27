import cv2
import os

def classify(image_path):
    img = cv2.imread(image_path)
    if img is None:
        return "unknown"
    avg = img.mean(axis=(0, 1))
    blue, green, red = avg[0], avg[1], avg[2]
    if green > red:
        return "NOT mulched"
    else:
        return "MULCHED"

for folder in ["Green Grass", "Mulched Grass"]:
    correct = 0
    total = 0
    for filename in os.listdir(folder):
        if filename.endswith(".jpg"):
            result = classify(os.path.join(folder, filename))
            expected = "NOT mulched" if folder == "Green Grass" else "MULCHED"
            if result == expected:
                correct += 1
            total += 1
    print(f"{folder}: {correct}/{total} correct")