"""End-to-end check of the PC bridge with a real Mosquitto broker.

Starts its own broker on loopback (anonymous, temporary config) and the bridge in --dry-run
mode, then plays the macropad with mosquitto_pub / mosquitto_sub: a prompt is typed and
acknowledged, repeats and retained messages are ignored, and a prompt with a line break is
rejected. It never touches your own broker or types on your PC.

Usage: python tests/integration.py [--mosquitto PATH_TO_mosquitto(.exe)]
"""
import argparse, json, os, shutil, subprocess, sys, tempfile, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PORT = 18831
DEVICE = "Device1"
PROMPT_TOPIC = f"PromptMacropad/{DEVICE}/prompt"
STATE_TOPIC = f"PromptMacropad/{DEVICE}/state"


def tool(mosquitto, name):
    folder = os.path.dirname(mosquitto)
    exe = os.path.join(folder, name + (".exe" if mosquitto.endswith(".exe") else ""))
    return exe if os.path.exists(exe) else shutil.which(name)


def publish(pub, payload, retain=False):
    # Through a file: a UTF-8 command line argument does not survive on Windows.
    with tempfile.NamedTemporaryFile("wb", suffix=".json", delete=False) as f:
        f.write(payload.encode("utf-8"))
    args = [pub, "-h", "127.0.0.1", "-p", str(PORT), "-t", PROMPT_TOPIC, "-f", f.name]
    if retain:
        args.append("-r")
    try:
        subprocess.run(args, check=True)
    finally:
        os.remove(f.name)


def states(sub, count=8):
    out = subprocess.run([sub, "-h", "127.0.0.1", "-p", str(PORT), "-t", STATE_TOPIC, "-C", str(count), "-W", "5"],
                         capture_output=True, text=True, encoding="utf-8").stdout
    return [json.loads(line) for line in out.splitlines() if line.strip()]


def wait_ack(sub, seq, result, timeout=8):
    end = time.time() + timeout
    while time.time() < end:
        for s in states(sub, 4):
            ack = s.get("ack")
            if ack and ack["seq"] == seq and ack["result"] == result:
                return s
    raise AssertionError(f"no ack {result} for seq {seq}")


def prompt(seq, text, boot="0a1b2c3d"):
    return json.dumps({"v": 1, "device": DEVICE, "boot": boot, "seq": seq, "label": "Test", "text": text},
                      ensure_ascii=False)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--mosquitto", default=shutil.which("mosquitto") or r"C:\Program Files\mosquitto\mosquitto.exe")
    mosquitto = parser.parse_args().mosquitto
    pub, sub = tool(mosquitto, "mosquitto_pub"), tool(mosquitto, "mosquitto_sub")
    if not os.path.exists(mosquitto) or not pub or not sub:
        sys.exit("Mosquitto not found: pass --mosquitto PATH")

    subprocess.run(["dotnet", "build", os.path.join(ROOT, "pc", "MacropadBridge"), "-nologo", "-v", "q"], check=True)
    work = tempfile.mkdtemp()
    conf = os.path.join(work, "mosquitto.conf")
    with open(conf, "w") as f:
        f.write(f"listener {PORT} 127.0.0.1\nallow_anonymous true\npersistence false\n")
    log = open(os.path.join(work, "bridge.log"), "w+", encoding="utf-8")
    broker = subprocess.Popen([mosquitto, "-c", conf], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    bridge = None
    try:
        time.sleep(1)
        # A retained prompt waiting on the broker must not be typed when the bridge (re)subscribes.
        publish(pub, prompt(1, "retained", boot="eeeeeeee"), retain=True)
        env = dict(os.environ, DOTNET_CLI_UI_LANGUAGE="en")
        bridge = subprocess.Popen(["dotnet", "run", "--no-build", "--project", os.path.join(ROOT, "pc", "MacropadBridge"), "--",
                                   "--broker", "127.0.0.1", "--mqtt-port", str(PORT), "--dry-run", "--pause", "0"],
                                  stdout=log, stderr=subprocess.STDOUT, env=env)

        first = states(sub, 2)
        assert first and first[0]["online"] and first[0]["state"] == "ready", first
        print("ok  the bridge publishes its state")

        text = "Revisión del código: ñ, € y 😀"
        publish(pub, prompt(1, text))
        done = wait_ack(sub, 1, "typed")
        assert done["ack"]["typed"] == done["ack"]["total"] == len(text.encode("utf-16-le")) // 2, done
        print("ok  a prompt is typed and acknowledged")

        publish(pub, prompt(1, "again"))
        time.sleep(1)
        s = states(sub, 2)[-1]
        assert s["ack"]["seq"] == 1 and s["ack"]["result"] == "typed", s
        print("ok  a repeated prompt is ignored")

        publish(pub, prompt(3, "two\\nlines".replace("\\n", "\n")))
        wait_ack(sub, 3, "rejected")
        print("ok  a prompt with a line break is rejected")

        publish(pub, prompt(1, "new boot", boot="ffffffff"))
        wait_ack(sub, 1, "typed")
        print("ok  a new boot starts again at seq 1")

        bridge.terminate()
        bridge.wait(10)
        log.seek(0)
        output = log.read()
        assert text in output and "again" not in output and "retained message" in output and "Ignored a message: retained message" in output, output
        assert "retained" not in output.replace("retained message", "") and "two" not in output, output
        print("ok  the retained prompt was ignored and only the accepted prompts were printed")
        print("All integration checks passed")
    except AssertionError:
        log.seek(0)
        print(log.read())
        raise
    finally:
        if bridge and bridge.poll() is None:
            bridge.kill()
        broker.kill()
        log.close()
        shutil.rmtree(work, ignore_errors=True)


if __name__ == "__main__":
    main()
