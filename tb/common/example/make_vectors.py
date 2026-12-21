import random, csv
random.seed(1)
with open("pipe3_vectors.csv", "w", newline="") as f:
    w = csv.writer(f)
    w.writerow(["in", "out"])
    for _ in range(200):
        x = random.randrange(256)
        w.writerow([x, (x + 3) % 256])