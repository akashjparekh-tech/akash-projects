import cv2
import os

for folder in ["Green Grass", "Mulched Grass"]:
    total = [0, 0, 0]
    count = 0
    for filename in os.listdir(folder):
        if filename.endswith(".jpg"):
            img = cv2.imread(os.path.join(folder, filename))
            if img is not None:
                avg = img.mean(axis=(0, 1))
                total[0] += avg[0]
                total[1] += avg[1]
                total[2] += avg[2]
                count += 1
    print(f"{folder} average color (Blue, Green, Red): {total[0]/count:.1f}, {total[1]/count:.1f}, {total[2]/count:.1f}")