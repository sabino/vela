"""Pass generated PCM in both directions through the real WebRTC helper.

No account, audio device, server, STUN service or persistent files are used.
A second helper built with VELA_TRANSPORT_TEST answers the local offer.
"""

import json
import math
import os
import selectors
import struct
import subprocess
import sys
import time


RATE = 24000
FRAMES = 100
SAMPLES = RATE // 50
FRAME_BYTES = SAMPLES * 2
FREQUENCIES = (440, 730)


def read_message(peer):
    with selectors.DefaultSelector() as ready:
        ready.register(peer.stdout, selectors.EVENT_READ)
        assert ready.select(35), "Voice connection timed out"
    line = peer.stdout.readline()
    if not line:
        raise RuntimeError("Voice transport failed", peer.poll())
    return json.loads(line)


def send(peer, data):
    pending = memoryview(data)
    while pending:
        written = peer.stdin.write(pending)
        assert written > 0
        pending = pending[written:]


def negotiate(peers):
    for index, label in enumerate(("offer", "answer")):
        message = read_message(peers[index])
        assert "opus/48000" in message[label].lower()
        send(peers[1 - index], json.dumps(message).encode() + b"\n")
    for peer in peers:
        assert read_message(peer)["transport"] == "ready"
    print("PASS DTLS, event channel and audio track", flush=True)


def tone(hz):
    count = FRAMES * SAMPLES
    values = [round(6200 * math.sin(2 * math.pi * hz * i / RATE)) for i in range(count)]
    return struct.pack(f"<{count}h", *values)


def exchange(peers):
    received = [bytearray(), bytearray()]
    waves = [tone(hz) for hz in FREQUENCIES]
    with selectors.DefaultSelector() as ready:
        for i, peer in enumerate(peers):
            ready.register(peer.stdout, selectors.EVENT_READ, i)
        started = time.monotonic()
        frame = 0
        while time.monotonic() - started < 6:
            if frame < FRAMES and time.monotonic() - started >= frame * 0.02:
                pos = frame * FRAME_BYTES
                for i, peer in enumerate(peers):
                    send(peer, waves[i][pos : pos + FRAME_BYTES])
                frame += 1
            delay = 0.025
            if frame < FRAMES:
                delay = max(0, min(0.02, frame * 0.02 - (time.monotonic() - started)))
            for key, _ in ready.select(delay):
                block = os.read(key.fd, 8192)
                assert block, ("Unexpected peer shutdown", peers[key.data].poll())
                received[key.data].extend(block)
            if all(len(data) >= FRAMES * FRAME_BYTES for data in received):
                break
    return received


def check_tone(data, expected):
    count = len(data) // 2
    assert count >= int(FRAMES * SAMPLES * 0.95), ("Too few samples", count)
    samples = struct.unpack(f"<{count}h", data)[1920:-720]
    rms = math.sqrt(sum(x * x for x in samples) / len(samples))
    hz = sum(x < 0 <= y for x, y in zip(samples, samples[1:])) * RATE / len(samples)
    print(f"{count} decoded samples, RMS {rms:.0f}, tone {hz:.1f} Hz", flush=True)
    assert 3000 < rms < 5500 and abs(hz - expected) < 8


def main(command):
    if not command:
        sys.exit("Provide a WebRTC test helper command")
    peers = []
    try:
        for arguments in ([], ["test-answer"]):
            peers.append(
                subprocess.Popen(
                    command + arguments,
                    stdin=subprocess.PIPE,
                    stdout=subprocess.PIPE,
                    stderr=subprocess.DEVNULL,
                    bufsize=0,
                )
            )
        negotiate(peers)
        for i, data in enumerate(exchange(peers)):
            check_tone(data, FREQUENCIES[1 - i])
        for peer in peers:
            peer.stdin.close()
        for peer in peers:
            assert peer.wait(timeout=6) == 0
        print("PASS synthetic full-duplex audio and shutdown")
    finally:
        for peer in peers:
            if peer.poll() is None:
                peer.kill()
                peer.wait()


if __name__ == "__main__":
    main(sys.argv[1:])
