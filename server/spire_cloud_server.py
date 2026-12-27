#!/usr/bin/env python3
"""
MySpire standalone cloud multiplayer relay server (Protocol v2 — Host-Authoritative).

Zero-dependency Python 3 asyncio server compatible with the MySpire TCP framing
protocol: 4-byte big-endian unsigned length prefix + UTF-8 JSON.

Features:
- Multi-room hosting (unique 6-char room codes, up to 4 players per room)
- Protocol version & content fingerprint validation on room create/join
- Monotonic `lobbyVersion` on lobby state updates
- Host-Authoritative routing:
  - `cmd_request` from clients -> authenticated & forwarded ONLY to Host
  - `state_snapshot` from Host -> cached (with latest full map) & broadcast to clients
    (or targeted to `targetActor` if present)
  - `cmd_rejected` from Host -> routed ONLY to target client
  - `sync_request` from client -> served immediately from cache (or forwarded to Host)
- In-game host disconnect cleanly notifies remaining clients with `room_closed`
- Heartbeat (`ping` -> `pong`) and stale/idle room reaper
- Lightweight HTTP health endpoint (`GET /health` or `GET /`) reporting `protocolVersion`
"""

from __future__ import annotations

import argparse
import asyncio
import json
import logging
import random
import secrets
import signal
import socket
import struct
import sys
import time
from dataclasses import dataclass, field
from typing import Dict, List, Optional, Tuple

MAX_FRAME_BYTES = 2 * 1024 * 1024
MAX_PLAYERS_PER_ROOM = 4
PROTOCOL_VERSION = 2
ROOM_CODE_ALPHABET = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789"
ROOM_CODE_LEN = 6

# Matches spire::LobbyPhase enum ints
PHASE_DISCONNECTED = 0
PHASE_WAITING_ROOM = 1
PHASE_CHAR_SELECT = 2
PHASE_IN_GAME = 3

logger = logging.getLogger("spire_cloud_server")


@dataclass
class MemberState:
    player_id: int
    display_name: str
    hero_class: int = 0
    connected: bool = True
    ready: bool = False
    resume_ticket: str = field(default_factory=lambda: secrets.token_hex(24), repr=False)

    def to_wire(self) -> dict:
        return {
            "id": self.player_id,
            "name": self.display_name,
            "hero": self.hero_class,
            "connected": self.connected,
            "ready": self.ready,
        }


@dataclass
class ClientSession:
    reader: asyncio.StreamReader
    writer: asyncio.StreamWriter
    peer_addr: str
    room_code: Optional[str] = None
    player_id: int = 0
    last_activity: float = field(default_factory=time.monotonic)
    closed: bool = False

    async def send_json(self, payload: dict) -> bool:
        if self.closed:
            return False
        try:
            raw = json.dumps(payload, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
            if not raw or len(raw) > MAX_FRAME_BYTES:
                return False
            header = struct.pack(">I", len(raw))
            self.writer.write(header + raw)
            await self.writer.drain()
            return True
        except (ConnectionError, OSError, asyncio.CancelledError):
            self.closed = True
            return False

    def close(self) -> None:
        if self.closed:
            return
        self.closed = True
        try:
            self.writer.close()
        except Exception:
            pass


@dataclass
class RoomState:
    room_code: str
    room_name: str
    tcp_port: int
    host_id: int = 1
    phase: int = PHASE_WAITING_ROOM
    seed: int = 0
    is_public: bool = True
    content_hash: str = ""
    lobby_version: int = 1
    next_player_id: int = 2
    next_seq: int = 0
    members: Dict[int, MemberState] = field(default_factory=dict)
    sessions: Dict[int, ClientSession] = field(default_factory=dict)
    checksums: Dict[int, int] = field(default_factory=dict)
    latest_snapshot: Optional[dict] = None
    latest_map_json: str = ""
    latest_map_version: int = 0
    created_at: float = field(default_factory=time.monotonic)
    last_activity: float = field(default_factory=time.monotonic)

    def touch(self) -> None:
        self.last_activity = time.monotonic()

    def bump_lobby_version(self) -> None:
        self.lobby_version += 1

    def connected_count(self) -> int:
        return sum(1 for m in self.members.values() if m.connected)

    def all_connected_ready(self) -> bool:
        connected = [m for m in self.members.values() if m.connected]
        return len(connected) >= 2 and all(m.ready for m in connected)

    def host_name(self) -> str:
        host = self.members.get(self.host_id)
        return host.display_name if host else "房主"

    def ordered_members_wire(self) -> List[dict]:
        return [self.members[pid].to_wire() for pid in sorted(self.members.keys())]

    def to_lobby_wire(self) -> dict:
        return {
            "roomCode": self.room_code,
            "roomName": self.room_name,
            "phase": self.phase,
            "seed": int(self.seed) & 0xFFFFFFFFFFFFFFFF,
            "lobbyVersion": self.lobby_version,
            "port": self.tcp_port,
            "members": self.ordered_members_wire(),
        }

    def to_summary_wire(self) -> dict:
        conn = self.connected_count()
        return {
            "roomCode": self.room_code,
            "roomName": self.room_name,
            "hostName": self.host_name(),
            "playerCount": conn,
            "maxPlayers": MAX_PLAYERS_PER_ROOM,
            "joinable": self.phase == PHASE_WAITING_ROOM and conn < MAX_PLAYERS_PER_ROOM,
            "phase": self.phase,
        }


def configure_tcp_socket(writer: asyncio.StreamWriter) -> None:
    sock = writer.get_extra_info("socket")
    if sock is None:
        return
    try:
        sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
    except OSError:
        pass
    try:
        sock.setsockopt(socket.SOL_SOCKET, socket.SO_KEEPALIVE, 1)
        if hasattr(socket, "TCP_KEEPIDLE"):
            sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_KEEPIDLE, 20)
        if hasattr(socket, "TCP_KEEPINTVL"):
            sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_KEEPINTVL, 8)
        if hasattr(socket, "TCP_KEEPCNT"):
            sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_KEEPCNT, 3)
    except OSError:
        pass


async def read_frame(reader: asyncio.StreamReader, timeout: float) -> Optional[dict]:
    try:
        header = await asyncio.wait_for(reader.readexactly(4), timeout=timeout)
    except (asyncio.IncompleteReadError, asyncio.TimeoutError, ConnectionError, OSError):
        return None
    (length,) = struct.unpack(">I", header)
    if length == 0 or length > MAX_FRAME_BYTES:
        logger.warning("Dropping client with invalid frame length=%d", length)
        return None
    try:
        body = await asyncio.wait_for(reader.readexactly(length), timeout=timeout)
    except (asyncio.IncompleteReadError, asyncio.TimeoutError, ConnectionError, OSError):
        return None
    try:
        obj = json.loads(body.decode("utf-8"))
    except (UnicodeDecodeError, json.JSONDecodeError):
        return None
    if not isinstance(obj, dict):
        return None
    return obj


class SpireCloudServer:
    def __init__(
        self,
        host: str = "0.0.0.0",
        port: int = 27555,
        health_port: int = 27557,
        max_rooms: int = 200,
        idle_timeout: float = 180.0,
    ) -> None:
        self.host = host
        self.port = port
        self.health_port = health_port
        self.max_rooms = max_rooms
        self.idle_timeout = idle_timeout

        self.start_time = time.monotonic()
        self.rooms: Dict[str, RoomState] = {}
        self.lock = asyncio.Lock()

        self._tcp_server: Optional[asyncio.AbstractServer] = None
        self._health_server: Optional[asyncio.AbstractServer] = None
        self._reaper_task: Optional[asyncio.Task] = None
        self._bound_tcp_port: int = port
        self._bound_health_port: int = health_port

    @property
    def bound_tcp_port(self) -> int:
        return self._bound_tcp_port

    @property
    def bound_health_port(self) -> int:
        return self._bound_health_port

    def _generate_room_code_locked(self) -> str:
        for _ in range(100):
            code = "".join(random.choice(ROOM_CODE_ALPHABET) for _ in range(ROOM_CODE_LEN))
            if code not in self.rooms:
                return code
        while True:
            code = "".join(random.choice(ROOM_CODE_ALPHABET) for _ in range(ROOM_CODE_LEN))
            if code not in self.rooms:
                return code

    async def start(self) -> None:
        self._tcp_server = await asyncio.start_server(
            self._handle_client,
            host=self.host,
            port=self.port,
            reuse_address=True,
        )
        tcp_sockets = self._tcp_server.sockets or []
        if tcp_sockets:
            self._bound_tcp_port = tcp_sockets[0].getsockname()[1]

        if self.health_port >= 0:
            self._health_server = await asyncio.start_server(
                self._handle_health_http,
                host=self.host,
                port=self.health_port,
                reuse_address=True,
            )
            hs = self._health_server.sockets or []
            if hs:
                self._bound_health_port = hs[0].getsockname()[1]

        self._reaper_task = asyncio.create_task(self._reaper_loop())
        logger.info(
            "MySpire Cloud Server v%d listening tcp=%s:%d health=%s:%d max_rooms=%d idle_timeout=%ds",
            PROTOCOL_VERSION,
            self.host,
            self._bound_tcp_port,
            self.host,
            self._bound_health_port if self._health_server else -1,
            self.max_rooms,
            int(self.idle_timeout),
        )

    async def stop(self) -> None:
        if self._reaper_task:
            self._reaper_task.cancel()
            try:
                await self._reaper_task
            except asyncio.CancelledError:
                pass
            self._reaper_task = None

        async with self.lock:
            for room in list(self.rooms.values()):
                for sess in list(room.sessions.values()):
                    sess.close()
            self.rooms.clear()

        if self._tcp_server:
            self._tcp_server.close()
            await self._tcp_server.wait_closed()
            self._tcp_server = None

        if self._health_server:
            self._health_server.close()
            await self._health_server.wait_closed()
            self._health_server = None

        logger.info("MySpire Cloud Server stopped")

    async def _reaper_loop(self) -> None:
        try:
            while True:
                await asyncio.sleep(30)
                now = time.monotonic()
                closed_sessions: List[ClientSession] = []
                async with self.lock:
                    stale_codes: List[str] = []
                    for code, room in self.rooms.items():
                        conn = room.connected_count()
                        if conn == 0:
                            stale_codes.append(code)
                        elif now - room.last_activity > self.idle_timeout:
                            stale_codes.append(code)
                    for code in stale_codes:
                        room = self.rooms.pop(code, None)
                        if room:
                            logger.info("Reaping idle/empty room=%s", code)
                            closed_sessions.extend(room.sessions.values())
                for sess in closed_sessions:
                    await sess.send_json({"type": "room_closed", "reason": "房间超时已关闭"})
                    sess.close()
        except asyncio.CancelledError:
            return

    async def _broadcast_room(self, targets: List[ClientSession], payload: dict) -> None:
        for sess in targets:
            await sess.send_json(payload)

    async def _handle_health_http(self, reader: asyncio.StreamReader, writer: asyncio.StreamWriter) -> None:
        try:
            req_line = await asyncio.wait_for(reader.readline(), timeout=5.0)
            while True:
                line = await asyncio.wait_for(reader.readline(), timeout=2.0)
                if not line or line in (b"\r\n", b"\n"):
                    break
            parts = req_line.decode("ascii", errors="ignore").strip().split()
            path = parts[1].split("?", 1)[0] if len(parts) >= 2 else "/"

            if path in ("/", "/health"):
                async with self.lock:
                    active_rooms = len(self.rooms)
                    connected_players = sum(r.connected_count() for r in self.rooms.values())
                body_dict = {
                    "status": "ok",
                    "protocolVersion": PROTOCOL_VERSION,
                    "uptimeSec": int(time.monotonic() - self.start_time),
                    "tcpPort": self._bound_tcp_port,
                    "activeRooms": active_rooms,
                    "connectedPlayers": connected_players,
                }
                body = json.dumps(body_dict, ensure_ascii=False).encode("utf-8")
                status_line = "HTTP/1.1 200 OK"
            else:
                body = json.dumps({"status": "not_found"}).encode("utf-8")
                status_line = "HTTP/1.1 404 Not Found"

            headers = (
                f"{status_line}\r\n"
                "Content-Type: application/json; charset=utf-8\r\n"
                f"Content-Length: {len(body)}\r\n"
                "Connection: close\r\n"
                "Access-Control-Allow-Origin: *\r\n"
                "\r\n"
            ).encode("ascii")
            writer.write(headers + body)
            await writer.drain()
        except Exception:
            pass
        finally:
            try:
                writer.close()
                await writer.wait_closed()
            except Exception:
                pass

    async def _handle_client(self, reader: asyncio.StreamReader, writer: asyncio.StreamWriter) -> None:
        configure_tcp_socket(writer)
        peer = writer.get_extra_info("peername")
        peer_str = f"{peer[0]}:{peer[1]}" if isinstance(peer, tuple) and len(peer) >= 2 else str(peer)
        session = ClientSession(reader=reader, writer=writer, peer_addr=peer_str)

        try:
            first = await read_frame(reader, timeout=15.0)
            if not first:
                return
            session.last_activity = time.monotonic()
            mtype = str(first.get("type", ""))

            if mtype == "list_rooms":
                async with self.lock:
                    rooms_wire = [
                        r.to_summary_wire()
                        for r in sorted(self.rooms.values(), key=lambda x: x.created_at, reverse=True)
                        if r.is_public and r.phase == PHASE_WAITING_ROOM and r.connected_count() > 0
                    ]
                await session.send_json({"type": "room_list", "rooms": rooms_wire})
                return

            if mtype == "create_room":
                ok = await self._on_create_room(session, first)
                if not ok:
                    return
            elif mtype == "join_room":
                ok = await self._on_join_room(session, first)
                if not ok:
                    return
            elif mtype == "ping":
                await session.send_json({"type": "pong", "ts": first.get("ts", 0)})
                return
            else:
                await session.send_json({
                    "type": "welcome",
                    "ok": False,
                    "reason": "不支持的初始请求类型",
                })
                return

            # A live client pings every five seconds, independently of room activity.
            read_timeout = 25.0
            while not session.closed:
                msg = await read_frame(reader, timeout=read_timeout)
                if msg is None:
                    break
                session.last_activity = time.monotonic()
                await self._dispatch_room_message(session, msg)
        except Exception as exc:
            logger.debug("Client handler error peer=%s err=%s", peer_str, exc)
        finally:
            await self._handle_disconnect(session)
            session.close()
            try:
                await writer.wait_closed()
            except Exception:
                pass

    async def _on_create_room(self, session: ClientSession, msg: dict) -> bool:
        proto = msg.get("protocolVersion")
        if proto != PROTOCOL_VERSION:
            await session.send_json({
                "type": "welcome",
                "ok": False,
                "reason": f"客户端联机协议版本不兼容（需要 v{PROTOCOL_VERSION}），请更新到最新版游戏",
            })
            return False

        name = str(msg.get("name", "")).strip()[:32] or "房主"
        room_name = str(msg.get("roomName", "")).strip()[:48] or f"{name} 的尖塔房间"
        content_hash = str(msg.get("contentHash", "")).strip()[:64]
        seed_raw = msg.get("seed", 0)
        try:
            seed = int(seed_raw) & 0xFFFFFFFFFFFFFFFF
        except (TypeError, ValueError):
            seed = 0
        is_public = bool(msg.get("isPublic", True))

        async with self.lock:
            if len(self.rooms) >= self.max_rooms:
                await session.send_json({
                    "type": "welcome",
                    "ok": False,
                    "reason": "服务器房间数已达上限，请稍后再试",
                })
                return False
            code = self._generate_room_code_locked()
            room = RoomState(
                room_code=code,
                room_name=room_name,
                tcp_port=self._bound_tcp_port,
                host_id=1,
                phase=PHASE_WAITING_ROOM,
                seed=seed,
                is_public=is_public,
                content_hash=content_hash,
                lobby_version=1,
            )
            host_member = MemberState(
                player_id=1,
                display_name=name,
                hero_class=0,
                connected=True,
                ready=False,
            )
            room.members[1] = host_member
            room.sessions[1] = session
            self.rooms[code] = room
            session.room_code = code
            session.player_id = 1
            lobby_wire = room.to_lobby_wire()

        logger.info("Room created code=%s host=%s hash=%s peer=%s", code, name, content_hash, session.peer_addr)
        return await session.send_json({
            "type": "welcome",
            "ok": True,
            "isHost": True,
            "playerId": 1,
            "roomCode": code,
            "protocolVersion": PROTOCOL_VERSION,
            "lobby": lobby_wire,
        })

    async def _on_join_room(self, session: ClientSession, msg: dict) -> bool:
        proto = msg.get("protocolVersion")
        if proto != PROTOCOL_VERSION:
            await session.send_json({
                "type": "welcome",
                "ok": False,
                "reason": f"客户端联机协议版本不兼容（需要 v{PROTOCOL_VERSION}），请更新到最新版游戏",
            })
            return False

        code = str(msg.get("roomCode", "")).strip().upper()
        name = str(msg.get("name", "")).strip()[:32]
        client_hash = str(msg.get("contentHash", "")).strip()[:64]
        if not code:
            await session.send_json({
                "type": "welcome",
                "ok": False,
                "reason": "请输入房间号",
            })
            return False

        broadcast_targets: List[ClientSession] = []
        lobby_wire: Optional[dict] = None
        assigned_id = 0

        async with self.lock:
            room = self.rooms.get(code)
            if room is None:
                reject = f"房间 {code} 不存在或已关闭"
            elif "resumeTicket" in msg:
                resume_id = msg.get("resumeId")
                ticket = msg.get("resumeTicket")
                member = room.members.get(resume_id) if type(resume_id) is int else None
                if (room.phase != PHASE_IN_GAME or not member or member.connected or
                        resume_id == room.host_id or room.content_hash != client_hash or
                        not isinstance(ticket, str) or not ticket.isascii() or
                        not secrets.compare_digest(ticket, member.resume_ticket)):
                    reject = "原席位无法恢复，请确认房主仍在线并稍后重试"
                else:
                    reject = ""
                    member.connected = True
                    assigned_id = resume_id
            elif room.phase != PHASE_WAITING_ROOM:
                reject = "游戏已开始，无法加入"
            elif room.connected_count() >= MAX_PLAYERS_PER_ROOM:
                reject = f"房间已满 ({MAX_PLAYERS_PER_ROOM}/{MAX_PLAYERS_PER_ROOM})"
            elif room.content_hash and client_hash and room.content_hash != client_hash:
                reject = "游戏资源/Mod 版本与房主不一致，无法联机"
            else:
                reject = ""
                assigned_id = room.next_player_id
                room.next_player_id += 1
                display_name = name or f"玩家{assigned_id}"
                room.members[assigned_id] = MemberState(
                    player_id=assigned_id,
                    display_name=display_name,
                    hero_class=(assigned_id - 1) % 4,
                    connected=True,
                    ready=False,
                )
            if not reject:
                ticket = room.members[assigned_id].resume_ticket
                room.sessions[assigned_id] = session
                session.room_code = code
                session.player_id = assigned_id
                room.bump_lobby_version()
                room.touch()
                lobby_wire = room.to_lobby_wire()
                broadcast_targets = [
                    s for pid, s in room.sessions.items()
                    if pid != assigned_id and not s.closed
                ]

        if reject:
            await session.send_json({
                "type": "welcome",
                "ok": False,
                "reason": reject,
            })
            return False

        logger.info("Player joined room=%s id=%d peer=%s", code, assigned_id, session.peer_addr)
        sent = await session.send_json({
            "type": "welcome",
            "ok": True,
            "isHost": False,
            "resumeTicket": ticket,
            "playerId": assigned_id,
            "roomCode": code,
            "protocolVersion": PROTOCOL_VERSION,
            "lobby": lobby_wire,
        })
        if not sent:
            return False
        await self._broadcast_room(broadcast_targets, {"type": "lobby_state", "lobby": lobby_wire})
        return True

    async def _dispatch_room_message(self, session: ClientSession, msg: dict) -> None:
        mtype = str(msg.get("type", ""))
        if mtype == "ping":
            async with self.lock:
                if session.room_code in self.rooms:
                    self.rooms[session.room_code].touch()
            await session.send_json({"type": "pong", "ts": msg.get("ts", 0)})
            return

        if not session.room_code:
            return

        outgoing: List[Tuple[List[ClientSession], dict]] = []

        async with self.lock:
            room = self.rooms.get(session.room_code)
            if room is None:
                return
            room.touch()
            is_host = (session.player_id == room.host_id)
            all_sessions = [s for s in room.sessions.values() if not s.closed]
            host_session = room.sessions.get(room.host_id)

            if mtype == "host_enter_char_select":
                if is_host and room.phase == PHASE_WAITING_ROOM and room.connected_count() > 1:
                    room.phase = PHASE_CHAR_SELECT
                    for m in room.members.values():
                        m.ready = False
                    room.bump_lobby_version()
                    outgoing.append((all_sessions, {"type": "lobby_state", "lobby": room.to_lobby_wire()}))

            elif mtype == "host_return_waiting":
                if is_host and room.phase == PHASE_CHAR_SELECT:
                    room.phase = PHASE_WAITING_ROOM
                    for m in room.members.values():
                        m.ready = False
                    room.bump_lobby_version()
                    outgoing.append((all_sessions, {"type": "lobby_state", "lobby": room.to_lobby_wire()}))

            elif mtype == "host_set_seed":
                if is_host:
                    try:
                        room.seed = int(msg.get("seed", 0)) & 0xFFFFFFFFFFFFFFFF
                    except (TypeError, ValueError):
                        pass
                    room.bump_lobby_version()
                    outgoing.append((all_sessions, {"type": "lobby_state", "lobby": room.to_lobby_wire()}))

            elif mtype == "select_hero":
                if room.phase == PHASE_CHAR_SELECT:
                    member = room.members.get(session.player_id)
                    hero = msg.get("hero")
                    if member and not member.ready and isinstance(hero, int):
                        member.hero_class = max(0, min(3, hero))
                        room.bump_lobby_version()
                        outgoing.append((all_sessions, {"type": "lobby_state", "lobby": room.to_lobby_wire()}))

            elif mtype == "set_ready":
                if room.phase == PHASE_CHAR_SELECT:
                    member = room.members.get(session.player_id)
                    ready = msg.get("ready")
                    if member and isinstance(ready, bool):
                        member.ready = ready
                        room.bump_lobby_version()
                        outgoing.append((all_sessions, {"type": "lobby_state", "lobby": room.to_lobby_wire()}))

            elif mtype == "host_start_game":
                if is_host and room.phase == PHASE_CHAR_SELECT and room.all_connected_ready():
                    override_raw = msg.get("seed", 0)
                    try:
                        override_seed = int(override_raw) & 0xFFFFFFFFFFFFFFFF
                    except (TypeError, ValueError):
                        override_seed = 0
                    if override_seed != 0:
                        room.seed = override_seed
                    if room.seed == 0:
                        room.seed = int(time.time() * 1000) & 0xFFFFFFFF
                    room.phase = PHASE_IN_GAME
                    room.next_seq = 0
                    room.checksums.clear()
                    room.latest_snapshot = None
                    room.latest_map_json = ""
                    room.latest_map_version = 0
                    room.bump_lobby_version()
                    start_msg = {
                        "type": "start_run",
                        "seed": room.seed,
                        "members": room.ordered_members_wire(),
                    }
                    lobby_msg = {"type": "lobby_state", "lobby": room.to_lobby_wire()}
                    outgoing.append((all_sessions, start_msg))
                    outgoing.append((all_sessions, lobby_msg))
                    logger.info("Room started game code=%s seed=%d players=%d",
                                room.room_code, room.seed, room.connected_count())

            elif mtype in ("cmd_request", "game_cmd"):
                if room.phase == PHASE_IN_GAME and isinstance(msg.get("cmd"), str):
                    try:
                        cmd_obj = json.loads(msg["cmd"])
                    except json.JSONDecodeError:
                        cmd_obj = None
                    if isinstance(cmd_obj, dict) and host_session and not host_session.closed:
                        room.next_seq += 1
                        cmd_obj["actor"] = session.player_id
                        cmd_obj["seq"] = room.next_seq
                        re_serialized = json.dumps(cmd_obj, ensure_ascii=False, separators=(",", ":"))
                        outgoing.append(([host_session], {"type": "cmd_request", "cmd": re_serialized}))

            elif mtype == "state_snapshot":
                if is_host and room.phase == PHASE_IN_GAME:
                    snap_ver = msg.get("stateVersion", 0)
                    map_val = msg.get("map", "")
                    map_ver = msg.get("mapVersion", 0)
                    if isinstance(map_val, str) and map_val:
                        room.latest_map_json = map_val
                        room.latest_map_version = int(map_ver) if isinstance(map_ver, int) else 0
                    target_actor = msg.get("targetActor")
                    if isinstance(target_actor, int) and target_actor > 0:
                        target_sess = room.sessions.get(target_actor)
                        if target_sess and not target_sess.closed:
                            outgoing.append(([target_sess], msg))
                    else:
                        prev_ver = room.latest_snapshot.get("stateVersion", 0) if isinstance(room.latest_snapshot, dict) else 0
                        if isinstance(snap_ver, int) and snap_ver >= prev_ver:
                            room.latest_snapshot = dict(msg)
                        clients = [s for pid, s in room.sessions.items() if pid != room.host_id and not s.closed]
                        if clients:
                            outgoing.append((clients, msg))

            elif mtype == "cmd_rejected":
                if is_host and room.phase == PHASE_IN_GAME:
                    target_actor = msg.get("actor")
                    if isinstance(target_actor, int):
                        target_sess = room.sessions.get(target_actor)
                        if target_sess and not target_sess.closed:
                            outgoing.append(([target_sess], msg))

            elif mtype == "sync_request":
                if room.phase == PHASE_IN_GAME and not is_host:
                    if isinstance(room.latest_snapshot, dict):
                        cached = dict(room.latest_snapshot)
                        if room.latest_map_json:
                            cached["map"] = room.latest_map_json
                            cached["mapVersion"] = room.latest_map_version
                        cached["events"] = []
                        outgoing.append(([session], cached))
                    elif host_session and not host_session.closed:
                        outgoing.append(([host_session], {
                            "type": "sync_request",
                            "actorId": session.player_id,
                            "knownVersion": msg.get("knownVersion", 0),
                        }))

            elif mtype == "checksum":
                tick = msg.get("tick")
                value = msg.get("value")
                if isinstance(tick, int) and isinstance(value, int):
                    prev = room.checksums.get(tick)
                    if prev is None:
                        room.checksums[tick] = value
                    elif prev != value:
                        logger.warning("Checksum mismatch room=%s tick=%d expected=%d got=%d",
                                       room.room_code, tick, prev, value)
                        outgoing.append((all_sessions, {
                            "type": "checksum_mismatch",
                            "tick": tick,
                        }))

        for targets, payload in outgoing:
            await self._broadcast_room(targets, payload)

    async def _handle_disconnect(self, session: ClientSession) -> None:
        code = session.room_code
        pid = session.player_id
        if not code:
            return
        session.room_code = None

        close_targets: List[ClientSession] = []
        close_reason = "房主已解散房间"
        lobby_targets: List[ClientSession] = []
        lobby_wire: Optional[dict] = None

        async with self.lock:
            room = self.rooms.get(code)
            if room is None:
                return
            current_sess = room.sessions.get(pid)
            if current_sess is not session:
                return
            room.sessions.pop(pid, None)

            if pid == room.host_id:
                self.rooms.pop(code, None)
                close_targets = [s for s in room.sessions.values() if not s.closed]
                close_reason = "房主已断开连接，联机对局结束" if room.phase == PHASE_IN_GAME else "房主已解散房间"
                logger.info("Room closed (host left, phase=%d) code=%s", room.phase, code)
            elif room.phase == PHASE_IN_GAME:
                member = room.members.get(pid)
                if member:
                    member.connected = False
                room.bump_lobby_version()
                if room.connected_count() == 0:
                    self.rooms.pop(code, None)
                    logger.info("Room removed (all in-game players disconnected) code=%s", code)
                else:
                    lobby_targets = [s for s in room.sessions.values() if not s.closed]
                    lobby_wire = room.to_lobby_wire()
            else:
                room.members.pop(pid, None)
                room.bump_lobby_version()
                lobby_targets = [s for s in room.sessions.values() if not s.closed]
                lobby_wire = room.to_lobby_wire()
                logger.info("Player left lobby room=%s id=%d", code, pid)

        for sess in close_targets:
            await sess.send_json({"type": "room_closed", "reason": close_reason})
            sess.close()

        if lobby_wire is not None and lobby_targets:
            await self._broadcast_room(lobby_targets, {"type": "lobby_state", "lobby": lobby_wire})


async def run_server(args: argparse.Namespace) -> None:
    server = SpireCloudServer(
        host=args.host,
        port=args.port,
        health_port=args.health_port,
        max_rooms=args.max_rooms,
        idle_timeout=args.idle_timeout,
    )
    await server.start()

    stop_event = asyncio.Event()
    loop = asyncio.get_running_loop()
    for sig_name in ("SIGINT", "SIGTERM"):
        sig = getattr(signal, sig_name, None)
        if sig is not None:
            try:
                loop.add_signal_handler(sig, stop_event.set)
            except (NotImplementedError, RuntimeError):
                pass

    try:
        await stop_event.wait()
    except (KeyboardInterrupt, asyncio.CancelledError):
        pass
    finally:
        await server.stop()


def build_arg_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description="MySpire Cloud Multiplayer Relay Server")
    parser.add_argument("--host", default="0.0.0.0", help="Bind address (default: 0.0.0.0)")
    parser.add_argument("--port", type=int, default=27555, help="Game TCP relay port (default: 27555)")
    parser.add_argument("--health-port", type=int, default=27557, help="HTTP health port (default: 27557)")
    parser.add_argument("--max-rooms", type=int, default=200, help="Max concurrent rooms (default: 200)")
    parser.add_argument("--idle-timeout", type=float, default=180.0, help="Idle room timeout seconds (default: 180)")
    parser.add_argument("--log-level", default="INFO", help="Logging level (default: INFO)")
    return parser


def main() -> int:
    parser = build_arg_parser()
    args = parser.parse_args()
    logging.basicConfig(
        level=getattr(logging, args.log_level.upper(), logging.INFO),
        format="%(asctime)s [%(levelname)s] %(name)s: %(message)s",
        stream=sys.stdout,
    )
    try:
        asyncio.run(run_server(args))
    except KeyboardInterrupt:
        return 0
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
