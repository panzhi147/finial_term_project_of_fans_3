#!/usr/bin/env python3
"""
Automated self-test for spire_cloud_server.py (Protocol v2 Host-Authoritative relay).
"""

from __future__ import annotations

import asyncio
import json
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import spire_cloud_server as srv


async def send_frame(writer: asyncio.StreamWriter, payload: dict) -> None:
    raw = json.dumps(payload, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
    writer.write(struct.pack(">I", len(raw)) + raw)
    await writer.drain()


async def recv_frame(reader: asyncio.StreamReader, timeout: float = 3.0) -> dict:
    hdr = await asyncio.wait_for(reader.readexactly(4), timeout=timeout)
    (length,) = struct.unpack(">I", hdr)
    body = await asyncio.wait_for(reader.readexactly(length), timeout=timeout)
    return json.loads(body.decode("utf-8"))


async def http_get(port: int, path: str) -> tuple[int, dict]:
    reader, writer = await asyncio.open_connection("127.0.0.1", port)
    try:
        req = f"GET {path} HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n".encode("ascii")
        writer.write(req)
        await writer.drain()
        raw = await asyncio.wait_for(reader.read(), timeout=3.0)
        head, _, body = raw.partition(b"\r\n\r\n")
        status_line = head.decode("ascii").splitlines()[0]
        code = int(status_line.split()[1])
        return code, json.loads(body.decode("utf-8"))
    finally:
        writer.close()
        await writer.wait_closed()


class CloudServerTest(unittest.IsolatedAsyncioTestCase):
    async def asyncSetUp(self) -> None:
        self.server = srv.SpireCloudServer(
            host="127.0.0.1",
            port=0,
            health_port=0,
            max_rooms=10,
            idle_timeout=60.0,
        )
        await self.server.start()
        self.tcp_port = self.server.bound_tcp_port
        self.health_port = self.server.bound_health_port

    async def asyncTearDown(self) -> None:
        await self.server.stop()

    async def _connect(self) -> tuple[asyncio.StreamReader, asyncio.StreamWriter]:
        return await asyncio.open_connection("127.0.0.1", self.tcp_port)

    async def test_health_and_v2_host_authoritative_flow(self) -> None:
        # 1. Health check exposes protocolVersion == 2
        code, body = await http_get(self.health_port, "/health")
        self.assertEqual(code, 200)
        self.assertEqual(body["status"], "ok")
        self.assertEqual(body["protocolVersion"], 2)
        self.assertEqual(body["activeRooms"], 0)
        self.assertEqual(body["connectedPlayers"], 0)

        # 2. Protocol mismatch rejected cleanly
        rb, wb = await self._connect()
        await send_frame(wb, {"type": "create_room", "name": "Old", "protocolVersion": 1})
        resp = await recv_frame(rb)
        self.assertEqual(resp["type"], "welcome")
        self.assertFalse(resp["ok"])
        wb.close()
        await wb.wait_closed()

        # 3. Host creates room with v2 + contentHash
        r1, w1 = await self._connect()
        await send_frame(w1, {
            "type": "create_room",
            "name": "HostAlice",
            "roomName": "CloudV2",
            "seed": 12345,
            "isPublic": True,
            "protocolVersion": 2,
            "contentHash": "0123456789abcdef",
        })
        w_resp = await recv_frame(r1)
        self.assertTrue(w_resp["ok"])
        self.assertTrue(w_resp["isHost"])
        self.assertEqual(w_resp["playerId"], 1)
        self.assertEqual(w_resp["protocolVersion"], 2)
        room_code = w_resp["roomCode"]
        lv1 = w_resp["lobby"]["lobbyVersion"]
        self.assertGreaterEqual(lv1, 1)

        # 4. Client with mismatched contentHash is rejected
        rm, wm = await self._connect()
        await send_frame(wm, {
            "type": "join_room",
            "roomCode": room_code,
            "name": "Modded",
            "protocolVersion": 2,
            "contentHash": "deadbeef00000000",
        })
        mm_resp = await recv_frame(rm)
        self.assertFalse(mm_resp["ok"])
        wm.close()
        await wm.wait_closed()

        # 5. Valid Client 2 joins
        r2, w2 = await self._connect()
        await send_frame(w2, {
            "type": "join_room",
            "roomCode": room_code.lower(),
            "name": "Bob",
            "protocolVersion": 2,
            "contentHash": "0123456789abcdef",
        })
        j_resp = await recv_frame(r2)
        self.assertTrue(j_resp["ok"])
        self.assertEqual(j_resp["playerId"], 2)
        h_lobby = await recv_frame(r1)
        self.assertEqual(h_lobby["type"], "lobby_state")
        lv2 = h_lobby["lobby"]["lobbyVersion"]
        self.assertGreater(lv2, lv1)

        # 6. Enter char select -> ready -> start game
        await send_frame(w1, {"type": "host_enter_char_select"})
        await recv_frame(r1); await recv_frame(r2)
        await send_frame(w1, {"type": "set_ready", "ready": True})
        await recv_frame(r1); await recv_frame(r2)
        await send_frame(w2, {"type": "set_ready", "ready": True})
        await recv_frame(r1); await recv_frame(r2)
        await send_frame(w1, {"type": "host_start_game", "seed": 77777})
        st1 = await recv_frame(r1); await recv_frame(r1)
        st2 = await recv_frame(r2); await recv_frame(r2)
        self.assertEqual(st1["type"], "start_run")
        self.assertEqual(st2["type"], "start_run")

        # 7. cmd_request from Client 2 goes ONLY to Host with spoofed actor overwritten
        fake_cmd = json.dumps({"seq": 999, "reqId": 42, "actor": 99, "type": 4, "ready": True})
        await send_frame(w2, {"type": "cmd_request", "cmd": fake_cmd})
        h_cmd = await recv_frame(r1)
        self.assertEqual(h_cmd["type"], "cmd_request")
        c_obj = json.loads(h_cmd["cmd"])
        self.assertEqual(c_obj["actor"], 2)
        self.assertEqual(c_obj["seq"], 1)
        self.assertEqual(c_obj["reqId"], 42)
        # Ensure Client 2 did NOT receive its own cmd_request back
        await send_frame(w2, {"type": "ping", "ts": 123})
        self.assertEqual((await recv_frame(r2))["type"], "pong")

        # 8. Host broadcasts state_snapshot -> cached + sent to Client 2 only
        snap1 = {
            "type": "state_snapshot",
            "stateVersion": 1,
            "mapVersion": 1,
            "appliedReqId": 42,
            "appliedActor": 2,
            "state": '{"ver":1}',
            "map": '{"act":1,"nodes":[]}',
            "events": [{"k": 17, "p": 2, "ba": True}],
        }
        await send_frame(w1, snap1)
        c2_snap1 = await recv_frame(r2)
        self.assertEqual(c2_snap1["type"], "state_snapshot")
        self.assertEqual(c2_snap1["stateVersion"], 1)
        self.assertEqual(c2_snap1["map"], '{"act":1,"nodes":[]}')

        # Subsequent delta snapshot omits map; cache retains latest map
        snap2 = {
            "type": "state_snapshot",
            "stateVersion": 2,
            "mapVersion": 1,
            "appliedReqId": 43,
            "appliedActor": 1,
            "state": '{"ver":2}',
            "events": [{"k": 9, "p": 1, "a": 6}],
        }
        await send_frame(w1, snap2)
        c2_snap2 = await recv_frame(r2)
        self.assertEqual(c2_snap2["stateVersion"], 2)
        self.assertNotIn("map", c2_snap2)

        # 9. Client 2 sync_request served directly from cloud cache with full map & empty events
        await send_frame(w2, {"type": "sync_request", "knownVersion": 0})
        sync_resp = await recv_frame(r2)
        self.assertEqual(sync_resp["type"], "state_snapshot")
        self.assertEqual(sync_resp["stateVersion"], 2)
        self.assertEqual(sync_resp["map"], '{"act":1,"nodes":[]}')
        self.assertEqual(sync_resp["events"], [])

        # 10. cmd_rejected routed ONLY to target client
        rej = {"type": "cmd_rejected", "reqId": 99, "actor": 2, "reason": "能量不足", "stateVersion": 2}
        await send_frame(w1, rej)
        c2_rej = await recv_frame(r2)
        self.assertEqual(c2_rej["type"], "cmd_rejected")
        self.assertEqual(c2_rej["reason"], "能量不足")

        # A dropped guest can reclaim only its own offline slot.
        self.assertNotIn("resumeTicket", str(h_lobby))
        w2.close()
        await w2.wait_closed()
        offline = await recv_frame(r1)
        self.assertFalse(offline["lobby"]["members"][1]["connected"])
        payload = {"type":"join_room", "roomCode":room_code, "name":"Bob", "protocolVersion":2,
                   "contentHash":"0123456789abcdef", "resumeId":2, "resumeTicket":"wrong"}
        bad_r, bad_w = await self._connect()
        await send_frame(bad_w, payload)
        self.assertFalse((await recv_frame(bad_r))["ok"])
        bad_w.close()
        await bad_w.wait_closed()
        r2, w2 = await self._connect()
        payload["resumeTicket"] = j_resp["resumeTicket"]
        await send_frame(w2, payload)
        resumed = await recv_frame(r2)
        self.assertEqual(resumed["playerId"], 2)
        self.assertTrue((await recv_frame(r1))["lobby"]["members"][1]["connected"])
        await send_frame(w2, {"type":"sync_request","knownVersion":0})
        self.assertEqual((await recv_frame(r2))["type"], "state_snapshot")

        # 11. In-game Host disconnect sends room_closed to Client 2 and cleans up room
        w1.close(); await w1.wait_closed()
        closed_msg = await recv_frame(r2)
        self.assertEqual(closed_msg["type"], "room_closed")
        w2.close(); await w2.wait_closed()
        await asyncio.sleep(0.1)
        _, body_after = await http_get(self.health_port, "/health")
        self.assertEqual(body_after["activeRooms"], 0)
        self.assertEqual(body_after["connectedPlayers"], 0)

    async def test_lobby_host_disconnect_closes_room(self) -> None:
        r1, w1 = await self._connect()
        await send_frame(w1, {"type": "create_room", "name": "H", "roomName": "R", "protocolVersion": 2})
        room_code = (await recv_frame(r1))["roomCode"]

        r2, w2 = await self._connect()
        await send_frame(w2, {"type": "join_room", "roomCode": room_code, "name": "C", "protocolVersion": 2})
        await recv_frame(r2)
        await recv_frame(r1)

        w1.close(); await w1.wait_closed()
        closed_msg = await recv_frame(r2)
        self.assertEqual(closed_msg["type"], "room_closed")
        w2.close(); await w2.wait_closed()


if __name__ == "__main__":
    unittest.main(verbosity=2)
