"""Reset the Glyph once and print its boot log for 8 s. Sends no command."""
import serial, time
s = serial.Serial("COM3", 115200, timeout=0.2)
s.dtr = False; s.rts = True; time.sleep(0.15); s.rts = False
end = time.time() + 8; out = b""
while time.time() < end:
    try: out += s.read(2048)
    except serial.SerialException:
        try: s.close()
        except Exception: pass
        time.sleep(0.2)
        try: s = serial.Serial("COM3", 115200, timeout=0.2)
        except serial.SerialException: pass
print(out.decode("utf8", "replace"))
