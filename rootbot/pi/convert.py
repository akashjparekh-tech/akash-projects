import os
from pillow_heif import register_heif_opener
from PIL import Image

register_heif_opener()

for folder in ["Green Grass", "Mulched Grass"]:
    for filename in os.listdir(folder):
        if filename.endswith(".HEIC"):
            img = Image.open(os.path.join(folder, filename))
            new_name = filename.replace(".HEIC", ".jpg")
            img.save(os.path.join(folder, new_name))
            print("Converted:", new_name)

print("All done!")
