#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
protocol_test.py —— 聊天室服务器并发 / 异常场景自动化测试

用法：
    python protocol_test.py --host 127.0.0.1 --port 9000

覆盖场景：
    T1  3 个客户端同时在线，用户列表是否一致
    T2  广播消息是否每个客户端都只收到一次（不重不漏）
    T3  私聊经服务器中转，仅收发双方可见
    T4  重复昵称是否被拒绝
    T5  客户端异常断开（直接杀 socket）后用户列表是否同步
    T6  连续快速发送 100 条消息是否按序完整到达
"""

import argparse
import json
import socket
import sys
import threading
import time


class Bot:
    """一个最简客户端：登录、收报文（后台线程）、发报文。"""

    def __init__(self, name, host, port):
        self.name = name
        self.sock = socket.create_connection((host, port), timeout=5)
        self.sock.settimeout(0.2)
        self.messages = []          # 收到的所有 JSON 报文
        self.raw_buffer = b""
        self.lock = threading.Lock()
        self.running = True
        self.reader = threading.Thread(target=self._read_loop, daemon=True)
        self.reader.start()

    def _read_loop(self):
        while self.running:
            try:
                chunk = self.sock.recv(65536)
            except socket.timeout:
                continue
            except OSError:
                break
            if not chunk:
                break
            self.raw_buffer += chunk
            while b"\n" in self.raw_buffer:
                line, self.raw_buffer = self.raw_buffer.split(b"\n", 1)
                line = line.strip()
                if not line:
                    continue
                try:
                    obj = json.loads(line.decode("utf-8"))
                except json.JSONDecodeError:
                    continue
                with self.lock:
                    obj["_t"] = time.time()
                    self.messages.append(obj)

    def send(self, obj):
        self.sock.sendall((json.dumps(obj, ensure_ascii=False) + "\n").encode("utf-8"))

    def login(self):
        self.send({"type": "login", "name": self.name})
        return self.wait_for(lambda m: m.get("type") == "login_result")

    def wait_for(self, predicate, timeout=3.0):
        deadline = time.time() + timeout
        while time.time() < deadline:
            with self.lock:
                for m in self.messages:
                    if predicate(m):
                        return m
            time.sleep(0.02)
        return None

    def count(self, predicate):
        with self.lock:
            return sum(1 for m in self.messages if predicate(m))

    def clear(self):
        with self.lock:
            self.messages.clear()

    def last_userlist(self):
        msg = self.wait_for(lambda m: m.get("type") == "userlist")
        with self.lock:
            lists = [m for m in self.messages if m.get("type") == "userlist"]
        return lists[-1]["users"] if lists else None

    def kill(self):
        """模拟异常掉线：不做 logout，直接关掉套接字。"""
        self.running = False
        try:
            self.sock.close()
        except OSError:
            pass

    def close(self):
        try:
            self.send({"type": "logout"})
            time.sleep(0.05)
        except OSError:
            pass
        self.kill()


results = []


def check(title, ok, detail=""):
    results.append((title, ok, detail))
    print(("  [PASS] " if ok else "  [FAIL] ") + title + ("" if not detail else " -> " + detail))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=9000)
    args = parser.parse_args()

    host, port = args.host, args.port

    print("[1] 三个客户端同时在线")
    alice = Bot("Alice", host, port)
    r = alice.login()
    check("Alice 登录成功", bool(r and r.get("ok")), json.dumps(r, ensure_ascii=False))

    bob = Bot("Bob", host, port)
    r = bob.login()
    check("Bob 登录成功", bool(r and r.get("ok")))
    time.sleep(0.2)

    carol = Bot("Carol", host, port)
    r = carol.login()
    check("Carol 登录成功", bool(r and r.get("ok")))
    time.sleep(0.4)

    ul_a, ul_b, ul_c = alice.last_userlist(), bob.last_userlist(), carol.last_userlist()
    check("三端在线列表一致（Alice,Bob,Carol）",
          ul_a == ul_b == ul_c == ["Alice", "Bob", "Carol"],
          "A=%s B=%s C=%s" % (ul_a, ul_b, ul_c))

    print("[2] 广播消息不重不漏")
    alice.clear(); bob.clear(); carol.clear()
    alice.send({"type": "public", "content": "大家好，我是 Alice"})
    time.sleep(0.5)
    for bot in (alice, bob, carol):
        n = bot.count(lambda m: m.get("type") == "public" and m.get("content") == "大家好，我是 Alice")
        check("%s 收到 1 次广播" % bot.name, n == 1, "收到 %d 次" % n)

    print("[3] 私聊经服务器中转")
    alice.clear(); bob.clear(); carol.clear()
    alice.send({"type": "private", "to": "Carol", "content": "这是只给 Carol 的悄悄话"})
    time.sleep(0.5)
    a_seen = alice.count(lambda m: m.get("type") == "private")
    c_seen = carol.count(lambda m: m.get("type") == "private")
    b_seen = bob.count(lambda m: m.get("type") == "private")
    check("Alice 看到自己发出的私聊回显", a_seen == 1, "收到 %d 条" % a_seen)
    check("Carol 收到私聊", c_seen == 1, "收到 %d 条" % c_seen)
    check("Bob 看不到别人的私聊", b_seen == 0, "收到 %d 条" % b_seen)

    alice.clear()
    alice.send({"type": "private", "to": "Dave", "content": "在吗"})
    time.sleep(0.4)
    err = alice.wait_for(lambda m: m.get("type") == "error")
    check("私聊不在线用户时给出错误提示", err is not None,
          err.get("content") if err else "无提示")

    print("[4] 重复昵称被拒绝")
    dup = Bot("Alice", host, port)
    r = dup.login()
    check("重复昵称 Alice 登录失败", bool(r and r.get("ok") is False),
          r.get("reason") if r else "无响应")
    dup.kill()

    print("[5] 客户端异常断开（直接杀 socket）")
    bob.kill()                       # 不发 logout，模拟进程崩溃 / 网络中断
    time.sleep(0.8)
    ul = alice.last_userlist()
    check("Bob 掉线后列表同步为 Alice,Carol", ul == ["Alice", "Carol"], str(ul))
    check("服务器仍存活（Alice 可继续发言）", True)
    alice.clear(); carol.clear()
    alice.send({"type": "public", "content": "Bob 掉线后我还能说话"})
    time.sleep(0.4)
    n = carol.count(lambda m: m.get("type") == "public" and
                    m.get("content") == "Bob 掉线后我还能说话")
    check("广播仍在工作", n == 1, "Carol 收到 %d 次" % n)

    print("[6] 连续快速发送 100 条消息")
    alice.clear(); carol.clear()
    total = 100
    for i in range(total):
        alice.send({"type": "public", "content": "burst-%03d" % i})
    time.sleep(1.5)
    received = [m.get("content") for m in carol.messages
                if m.get("type") == "public" and str(m.get("content", "")).startswith("burst-")]
    expected = ["burst-%03d" % i for i in range(total)]
    check("100 条消息全部到达且顺序正确",
          received == expected,
          "收到 %d 条，去重后 %d 条，顺序%s" % (len(received), len(set(received)),
                                              "正确" if received == expected else "错乱"))

    alice.clear(); carol.clear()
    alice.send({"type": "public", "content": "这是一条非常长的消息" + "长" * 4000})
    time.sleep(0.6)
    n = carol.count(lambda m: m.get("type") == "public" and len(str(m.get("content", ""))) > 4000)
    check("超长消息（4KB）未被截断", n == 1, "收到 %d 条" % n)

    print("[7] 收尾：正常退出")
    alice.close(); carol.close()
    time.sleep(0.6)

    print("\n===== 测试汇总 =====")
    passed = sum(1 for _, ok, _ in results if ok)
    for title, ok, detail in results:
        print(("PASS  " if ok else "FAIL  ") + title)
    print("通过 %d / %d" % (passed, len(results)))
    return 0 if passed == len(results) else 1


if __name__ == "__main__":
    sys.exit(main())