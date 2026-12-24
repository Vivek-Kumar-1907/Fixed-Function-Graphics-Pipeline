from PIL import Image
img = Image.open("input.png").convert("RGB").resize((320, 240))
with open("image.hex", "w") as f:
    for y in range(240):            #320*y+x
        for x in range(320):
            r, g, b = img.getpixel((x, y))     
            word = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
            f.write(f"{word:04x}\n")     