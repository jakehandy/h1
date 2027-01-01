"""tests/usblevel.txt's recordings: python3 tests/usblevel.py DIR"""
import array, math, sys, wave


def db(name):
    w = wave.open(f"{sys.argv[1]}/{name}")
    a, ch = array.array("h", w.readframes(w.getnframes())), w.getnchannels()
    a = a[0::ch]
    return 20 * math.log10(math.sqrt(sum(x * x for x in a) / len(a)) / 32768 + 1e-9)


usb = [db(f"lv_usb{i}.wav") for i in (1, 2, 3)]
out = [db(f"lv_out{i}.wav") for i in (1, 2, 3)]
print("usb level: USB %.1f %.1f %.1f dB, speaker %.1f %.1f %.1f dB" % (*usb, *out))
ok = max(usb) - min(usb) < 1.5 and usb[0] > -40       # (a note is never quite the same twice)
ok = ok and out[0] - out[1] > 25 and 21 < out[0] - out[2] < 27   # 4th power: a third -37 dB, a half -24 dB
sys.exit(0 if ok else "usb level: not as MASTER and MAX VOL say")
