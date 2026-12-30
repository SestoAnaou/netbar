#!/usr/bin/env python3
"""NetBar 三端集成测试，仅依赖 Python 标准库。"""
import json
import os
from pathlib import Path
import signal
import socket
import sqlite3
import uuid
import struct
import subprocess
import sys
import tempfile
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

ROOT = Path(__file__).resolve().parents[1]
BUILD = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "build/Qt_6_12_1_for_macOS_Debug"
SERVER = BUILD / "netbar_server"
CLIENT = BUILD / "netbar_client"
AI = BUILD / "netbar_ai"


def frame(message):
    body = json.dumps(message, ensure_ascii=False).encode()
    return struct.pack(">I", len(body)) + body


class Client:
    def __init__(self):
        self.sock = socket.create_connection(("127.0.0.1", 9000), timeout=5)
        self.buffer = b""
        self.next_id = 1
        self.events = []

    def close(self):
        self.sock.close()

    def receive(self):
        while len(self.buffer) < 4:
            self.buffer += self.sock.recv(65536)
        length = struct.unpack(">I", self.buffer[:4])[0]
        while len(self.buffer) < 4 + length:
            self.buffer += self.sock.recv(65536)
        body = self.buffer[4:4 + length]
        self.buffer = self.buffer[4 + length:]
        return json.loads(body)

    def login(self, role="admin"):
        hello = assert_ok(self.request("hello"))
        if hello["setup"]:
            return assert_ok(self.request("setup",password="test-admin",cashier="test-cashier"))
        return assert_ok(self.request("login",role=role,password="test-"+role))

    def request(self, cmd, **fields):
        if cmd == "recharge":
            fields.setdefault("txn",str(uuid.uuid4()))
        if cmd == "stop" and "quote" not in fields:
            preview = assert_ok(self.request("preview",session_id=fields["session_id"]))
            fields["quote"] = preview["quote"]
        request_id = str(self.next_id)
        self.next_id += 1
        self.sock.sendall(frame({"id": request_id, "cmd": cmd, **fields}))
        while True:
            response = self.receive()
            if response.get("event"):
                self.events.append(response)
            elif response.get("id") == request_id:
                return response

    def wait_event(self, name, timeout=8):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            for index, event in enumerate(self.events):
                if event.get("event") == name:
                    return self.events.pop(index)
            self.sock.settimeout(max(0.1, deadline - time.monotonic()))
            message = self.receive()
            if message.get("event"):
                self.events.append(message)
        raise AssertionError(f"等待事件超时: {name}")


class MockAiHandler(BaseHTTPRequestHandler):
    requests = []
    authorizations = []
    paths = []

    def do_POST(self):
        length = int(self.headers.get("Content-Length", "0"))
        payload = json.loads(self.rfile.read(length))
        self.requests.append(payload)
        self.authorizations.append(self.headers.get("Authorization", ""))
        self.paths.append(self.path)
        body = json.dumps({
            "choices": [{"message": {"content": "模拟 AI 回答：已收到问题和营业报表。"}}]
        }, ensure_ascii=False).encode()
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *_):
        pass


def wait_port(port, process, timeout=8):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if process.poll() is not None:
            raise RuntimeError(f"进程提前退出，退出码: {process.returncode}")
        try:
            with socket.create_connection(("127.0.0.1", port), timeout=0.2):
                return
        except OSError:
            time.sleep(0.1)
    raise RuntimeError(f"端口 {port} 启动超时")


def stop_process(process):
    if process and process.poll() is None:
        process.terminate()
        try:
            process.wait(timeout=5)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait(timeout=5)


def assert_ok(response):
    assert response.get("ok"), response
    return response.get("data")


def main():
    for binary in (SERVER, CLIENT, AI):
        if not binary.exists():
            raise FileNotFoundError(f"找不到可执行文件: {binary}")

    MockAiHandler.requests = []
    MockAiHandler.authorizations = []
    MockAiHandler.paths = []
    httpd = ThreadingHTTPServer(("127.0.0.1", 0), MockAiHandler)
    http_thread = threading.Thread(target=httpd.serve_forever, daemon=True)
    http_thread.start()

    server = ai = ui = None
    client = None
    with tempfile.TemporaryDirectory(prefix="netbar-test-") as temp:
        temp_path = Path(temp)
        server_log = open(temp_path / "server.log", "w+")
        ai_log = open(temp_path / "ai.log", "w+")
        ui_log = open(temp_path / "ui.log", "w+")
        try:
            env = os.environ.copy()
            env["NETBAR_AI_BASE_URL"] = f"http://127.0.0.1:{httpd.server_port}/v1"
            env["NETBAR_AI_API_KEY"] = "integration-test-key"
            env["NETBAR_AI_MODEL"] = "integration-test-model"
            ai = subprocess.Popen([str(AI)], cwd=temp, env=env, stdout=ai_log, stderr=subprocess.STDOUT)
            wait_port(9100, ai)
            server = subprocess.Popen([str(SERVER), "1"], cwd=temp, stdout=server_log, stderr=subprocess.STDOUT)
            wait_port(9000, server)
            time.sleep(0.5)
            client = Client()
            assert not client.request("members")["ok"]
            assert client.login() == "admin"

            machines = assert_ok(client.request("machines"))
            assert len(machines) == 12
            assert machines[0]["area"] == "大厅·标准区" and machines[0]["cpu"] == "i5-12400F"
            assert machines[8]["area"] == "包间 A" and machines[8]["gpu"] == "RTX 4070"
            assert machines[11]["area"] == "包间 B" and machines[11]["unit_price"] == 250
            status = assert_ok(client.request("status"))
            assert status["ai_connected"] and status["server_time"] > 0

            other = Client()
            assert not other.request("login",role="admin",password="wrong")["ok"]
            assert other.login("cashier") == "cashier"
            assert not other.request("save_pricing",rules=assert_ok(client.request("pricing")),actor="admin")["ok"]
            assert not other.request("audit")["ok"]
            member_id = assert_ok(client.request("add_member", name="测试会员"))
            assert_ok(client.request("recharge", member_id=member_id, amount=2000))
            session_id = assert_ok(client.request("start", machine_id=1, member_id=member_id))
            duplicate = client.request("start", machine_id=1, member_id=0)
            assert not duplicate.get("ok"), duplicate
            fee = assert_ok(client.request("stop", session_id=session_id, method="balance"))["fee"]
            assert fee == 100

            guest_session = assert_ok(client.request("start", machine_id=2, member_id=0))
            assert_ok(client.request("stop", session_id=guest_session, method="cash"))

            report = assert_ok(client.request("report", **{"from": 0}))
            dashboard = assert_ok(client.request("dashboard"))
            assert dashboard["recharged"] == 2000
            assert sum(r["income"] for r in dashboard["hourly"]) == 200
            assert [r["name"] for r in dashboard["recent"]] == ["散客", "测试会员"]
            assert "recent" not in report
            assert report["daily"] and report["monthly"] and report["machines"]
            assert sum(row["orders"] for row in report["daily"]) == 2
            assert sum(row["income"] for row in report["daily"]) == 200
            assert all("seconds" in row for row in report["daily"] + report["monthly"])
            assert {row["method"] for row in report["payments"]} == {"balance", "cash"}

            room_session = assert_ok(client.request("start", machine_id=12, member_id=0))
            room_fee = assert_ok(client.request("stop", session_id=room_session, method="qrcode"))["fee"]
            assert room_fee == 250

            answer = assert_ok(client.request("ask_ai", question="分析营业情况", **{"from": 0}))["answer"]
            assert "模拟 AI 回答" in answer
            assert MockAiHandler.requests and "营业报表 JSON" in MockAiHandler.requests[-1]["messages"][-1]["content"]
            assert MockAiHandler.authorizations[-1] == "Bearer integration-test-key"
            assert MockAiHandler.requests[-1]["model"] == "integration-test-model"
            assert MockAiHandler.paths[-1] == "/v1/chat/completions"

            # UI 临时配置优先且仅作用于本次请求，下一次空配置仍回退到环境变量。
            temporary_key = "temporary-ui-test-key"
            answer = assert_ok(client.request(
                "ask_ai", question="使用临时密钥分析", api_key=temporary_key,
                base_url=f"http://127.0.0.1:{httpd.server_port}/v1", model="deepseek-flash", **{"from": 0}
            ))["answer"]
            assert "模拟 AI 回答" in answer
            assert MockAiHandler.authorizations[-1] == f"Bearer {temporary_key}"
            assert MockAiHandler.requests[-1]["model"] == "deepseek-flash"
            assert_ok(client.request("ask_ai", question="恢复环境变量配置", **{"from": 0}))
            assert MockAiHandler.authorizations[-1] == "Bearer integration-test-key"
            assert MockAiHandler.requests[-1]["model"] == "integration-test-model"

            # 环境变量 Key 只能发往启动时配置的地址，不能被本机请求改写到其他接口。
            request_count = len(MockAiHandler.requests)
            redirected = assert_ok(client.request(
                "ask_ai", question="验证环境变量密钥地址固定", api_key="",
                base_url="http://localhost:1/v1", model="ignored-model", **{"from": 0}
            ))
            assert "模拟 AI 回答" in redirected["answer"]
            assert len(MockAiHandler.requests) == request_count + 1
            assert MockAiHandler.authorizations[-1] == "Bearer integration-test-key"
            assert MockAiHandler.paths[-1] == "/v1/chat/completions"
            assert MockAiHandler.requests[-1]["model"] == "integration-test-model"

            request_count = len(MockAiHandler.requests)
            insecure = client.request("ask_ai", question="拒绝明文远程接口", api_key=temporary_key,
                                      base_url="http://example.com", model="deepseek-flash", **{"from": 0})
            assert not insecure.get("ok") and "HTTPS" in insecure.get("error", ""), insecure
            assert len(MockAiHandler.requests) == request_count

            low_member = assert_ok(client.request("add_member", name="低余额会员"))
            assert_ok(client.request("recharge", member_id=low_member, amount=150))
            low_session = assert_ok(client.request("start", machine_id=3, member_id=low_member))
            assert client.wait_event("low_balance")["session_id"] == low_session
            stopped = client.wait_event("auto_stop")
            assert stopped["session_id"] == low_session and stopped["fee"] == 100
            members = assert_ok(client.request("members"))
            assert next(row for row in members if row["id"] == low_member)["balance"] == 50

            # 本金、赠送、会员折扣和套餐统一由服务端核算。
            baseline = sum(r["income"] for r in assert_ok(client.request("report"))["daily"])
            gold = assert_ok(client.request("add_member", name="套餐会员"))
            txn = str(uuid.uuid4())
            topup = assert_ok(other.request("recharge", member_id=gold, amount=10000, txn=txn))
            other.close()
            assert assert_ok(client.request("recharge",member_id=gold,amount=10000,txn=txn)) == topup
            assert not client.request("recharge",member_id=gold,amount=999,txn=txn)["ok"]
            assert len(assert_ok(client.request("history",search=txn))["rows"]) == 1
            assert topup == {"amount": 10000, "bonus": 2500, "credited": 12500}
            def account():
                return next(m for m in assert_ok(client.request("members")) if m["id"] == gold)
            assert account()["level"] == "白银" and account()["principal"] == 10000
            sid = assert_ok(client.request("start", machine_id=1, member_id=gold))
            assert assert_ok(client.request("machines"))[0]["rate"] == 95
            cost = assert_ok(client.request("stop", session_id=sid))["fee"]
            assert cost % 95 == 0
            assert account()["bonus"] == 2500 - cost and account()["principal"] == 10000
            assert_ok(client.request("recharge", member_id=gold, amount=20000))
            assert account()["level"] == "黄金" and account()["paid"] == 30000
            assert not client.request("start", machine_id=1, plan="不存在")["ok"]
            rules = assert_ok(client.request("pricing"))
            plan = rules["plans"][0]
            fixed = assert_ok(client.request("start", machine_id=5, member_id=gold, plan=plan["name"]))
            assert assert_ok(client.request("machines"))[4]["fee"] == 1500
            quote = assert_ok(client.request("preview",session_id=fixed))
            assert quote["plan_fee"] == 1500 and quote["timed"] == 0 and quote["bonus"] == 1500
            assert not client.request("stop",session_id=fixed,quote="wrong")["ok"]
            assert assert_ok(client.request("stop", session_id=fixed))["fee"] == 1500
            assert account()["spent"] == 1500 + cost
            detail = assert_ok(client.request("receipt",session_id=fixed))
            assert detail["balance_after"] == account()["balance"] and detail["actor"] == "admin"
            assert assert_ok(client.request("history",search="套餐",machine=5,method="balance"))["rows"][0]["id"]==fixed
            assert not assert_ok(client.request("history",search="不存在"))["rows"]
            assert any(r["actor"]=="cashier" for r in assert_ok(client.request("audit",search=txn))["rows"])
            report = assert_ok(client.request("report"))
            assert sum(r["income"] for r in report["daily"]) == baseline
            assert report["credits"][0]["gifted"] == 8500
            auto = assert_ok(client.request("start", machine_id=6, member_id=gold,
                                            plan=plan["name"], stop_at_end=True))
            convert = assert_ok(client.request("start", machine_id=7, plan=plan["name"]))
            intact = assert_ok(client.request("start", machine_id=8, plan=plan["name"]))
            plan["enabled"] = False
            rules["rates"][6]["unit_price"] = 300
            rules["gifts"][2]["bonus"] = 2600
            updated = assert_ok(client.request("save_pricing", rules=rules))
            assert not client.request("save_pricing", rules=rules)["ok"]
            assert not client.request("start", machine_id=2, plan=plan["name"])["ok"]
            updated["levels"][0]["enabled"] = False
            assert not client.request("save_pricing", rules=updated)["ok"]
            recovery_session = assert_ok(client.request("start", machine_id=4, member_id=0))
            client.close()
            client = None
            stop_process(server)
            server = None
            # 只移动临时库中两个套餐的截止时间，模拟关机期间到期。
            with sqlite3.connect(temp_path / "netbar.db") as db:
                db.execute("UPDATE session SET next_at=?,expires=? WHERE id IN (?,?)",
                           (int(time.time()),int(time.time()),auto,convert))
            time.sleep(2.2)
            server = subprocess.Popen([str(SERVER), "1"], cwd=temp, stdout=server_log, stderr=subprocess.STDOUT)
            wait_port(9000, server)
            client = Client()
            assert not client.request("members")["ok"]
            assert client.login() == "admin"
            recovered = next(row for row in assert_ok(client.request("machines")) if row["id"] == 4)
            assert recovered["session_id"] == recovery_session and recovered["fee"] >= 300, recovered
            assert_ok(client.request("stop", session_id=recovery_session, method="qrcode"))

            assert assert_ok(client.request("recharge",member_id=gold,amount=10000,txn=txn)) == topup
            seats = assert_ok(client.request("machines"))
            assert seats[5]["session_id"] is None and seats[6]["fee"] >= 1650, seats[5:8]
            assert seats[6]["unit_price"] == 300 and seats[6]["rate"] == 150
            assert seats[7]["fee"] == 1500 and seats[7]["session_id"] == intact
            assert account()["spent"] == 3000 + cost
            assert assert_ok(client.request("recharge", member_id=gold, amount=10000))["bonus"] == 2600
            assert not assert_ok(client.request("pricing"))["plans"][0]["enabled"]
            assert_ok(client.request("stop", session_id=convert, method="cash"))
            assert_ok(client.request("stop", session_id=intact, method="cash"))
            ui = subprocess.Popen([str(CLIENT), "-platform", "offscreen"], cwd=temp,
                                  stdout=ui_log, stderr=subprocess.STDOUT)
            time.sleep(2)
            assert ui.poll() is None, "UI 离屏启动失败"

            for log in (server_log, ai_log, ui_log):
                log.flush()
                log.seek(0)
                content = log.read()
                assert temporary_key not in content and "integration-test-key" not in content, "日志泄露了 API Key"

            print("PASS: 登录、角色权限、操作日志、结算预览、流水筛选、跨重启充值去重")
            print("PASS: 分账、会员折扣、套餐定价与到期恢复、运营规则保存和停用")
            print("PASS: 三端编译产物可运行")
            print("PASS: 12 机位配置、包间价格、上机、重复占用拦截、会员/散客结算")
            print("PASS: 余额提醒与自动下机、停机补算")
            print("PASS: 日/月/机位报表、时长与支付方式聚合、连接状态")
            print("PASS: AI 问答、临时密钥优先、环境变量兜底、HTTPS 限制与日志脱敏、图表 UI 离屏启动")
        except Exception:
            for name, log in (("服务端", server_log), ("AI 端", ai_log), ("UI", ui_log)):
                log.flush()
                log.seek(0)
                content = log.read()
                if content:
                    print(f"\n--- {name}日志 ---\n{content}", file=sys.stderr)
            raise
        finally:
            if client:
                client.close()
            stop_process(ui)
            stop_process(server)
            stop_process(ai)
            server_log.close()
            ai_log.close()
            ui_log.close()
            httpd.shutdown()
            httpd.server_close()
            http_thread.join(timeout=3)


if __name__ == "__main__":
    main()
