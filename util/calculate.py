import csv
import math
import sys

k1 = 1
k2 = 2

def calculate_bias(rows):
    count = len(rows)
    total = sum(float(row['flow_L_s']) for row in rows)
    return int(total/count)

def calculate_deviation(rows , bias):
    n = len(rows)
    add = sum((float(row['flow_L_s']) - bias) ** 2 for row in rows)
    return round(math.sqrt(add / (n - 1)))

def calculate_volume(rows, bias):
    add = 0
    for row in rows:
        f = float(row["flow_L_s"])-bias
        add += (f*k1 + f*abs(f)*k2) * int(row["timestamp_us"])
    return add / (10e-6)

def calculate_time(rows):
    acc = 0
    for row in rows:
        acc += int(row["timestamp_us"])
    return acc/10e-6

def main():
    f = open(file, 'r')
    reader = csv.DictReader(f)
    rows = list(reader)
    bias = calculate_bias(rows)
    deviation = calculate_deviation(rows, bias)
    volume = calculate_volume(rows, bias)
    print(f"Data read for {calculate_time(rows)} seconds")
    print(f"Bias: {bias}")
    print(f"Deviation: {deviation}")
    print(f"Volume: {volume}")

file = sys.argv[1]
main()
