"""Send ONE command to the IR calibration tool on the Glyph C5 and log the reply.
Usage: python send.py <command>   (t0..t3, s0..s3, show, save, ?)"""
import sys, time, datetime, pathlib, serial
cmd = sys.argv[1]
s = serial.Serial(); s.port = "COM3"; s.baudrate = 115200; s.timeout = 0.2; s.write_timeout = 2
s.dtr = False; s.rts = False          # avoid the USB reset sequence, captures live in RAM
s.open(); time.sleep(0.2); s.reset_input_buffer()
s.write((cmd + "\n").encode()); out = b""; end = time.time() + 6; last = None
while time.time() < end:
    d = s.read(512)
    if d: out += d; last = time.time()
    elif last and out.endswith(b"\n") and time.time() - last > 0.6: break
s.close()
text = out.decode("utf8", "replace").strip() or "NO REPLY"
print(text)
with open(pathlib.Path(__file__).with_name("results.log"), "a", encoding="utf8") as f:
    f.write(f"{datetime.datetime.now():%Y-%m-%d %H:%M:%S} > {cmd}\n{text}\n")
