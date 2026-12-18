#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""burst_repro.py —— 最小复现：两个客户端 + 连续快速发送 100 条消息"""
import json, socket, sys, threading, time

PORT = int(sys.argv[1]) if len(sys.argv) > 1 else 9100


class C:
    def __init__(self, name):
        self.s = socket.create_connection(("127.0.0.1", PORT), timeout=5)
        self.s.settimeout(0.2)
        self.buf = b""
        self.msgs = []
        self.on = True
        threading.Thread(target=self.loop, daemon=True).start()
        self.send({"type": "login", "name": name})

    def loop(self):
        while self.on:
            try:
                d = self.s.recv(65536)
            except socket.timeout:
                continue
            except OSError:
                break
            if not d:
                break
            self.buf += d
            while b"\n" in self.buf:
                line, self.buf = self.buf.split(b"\n", 1)
                if line.strip():
                    self.msgs.append(json.loads(line.decode()))

    def send(self, o):
        self.s.sendall((json.dumps(o, ensure_ascii=False) + "\n").encode())


a = C("Alice")
time.sleep(0.2)
b = C("Bob")
time.sleep(0.5)
for i in range(100):
    a.send({"type": "public", "content": "burst-%03d" % i})
time.sleep(1.5)
got = [m.get("content") for m in b.msgs if m.get("type") == "public"]
print("Bob 收到 %d 条，期望 100 条" % len(got))
print("顺序正确:", got == ["burst-%03d" % i for i in range(100)])
a.on = b.on = False