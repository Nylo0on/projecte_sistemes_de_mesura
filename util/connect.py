import serial
import sys
from datetime import datetime, date

def get_file_name():
    now = datetime.now()
    return "data/" + now.strftime("%Y%m%d_%H-%M-%S") + ".csv"

def main():
    ser = serial.Serial(port=COM, baudrate=BAUD, bytesize=serial.EIGHTBITS, parity=serial.PARITY_NONE, stopbits=serial.STOPBITS_ONE, timeout=1)
    f = open(get_file_name(), "w")
    try:
        f.write("timestamp_us,flow_L_s,temperature_C,humidity_RH,pressure_atm\n");
        while(True):
            data = ser.readline()
            if "PC" in data.decode('utf-8', errors='replace').strip():
                break
        while(True):
            data = ser.readline()
            msg = data.decode('utf-8', errors='replace').strip()
            f.write(msg + "\n")
            print(msg)
    except KeyboardInterrupt:
        f.close()
        print("Data saved successfully")


COM = sys.argv[1]
BAUD = 1000000#sys.argv[2]
print(f"COM: {COM}\nBaudrate: {BAUD}")
main()
