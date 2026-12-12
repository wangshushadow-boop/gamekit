"""本机 WebRTC 满连接压测，命令和指标见 docs/scene-stress.md。"""
import asyncio
import sys
import time

from flatbuffers import flexbuffers

import lan_test
from rtc_test_peer import Peer


class LoadPeer(Peer):
    latest = None

    def decode_frame(self, raw):
        # 保留真实解包和回执，只展开本测试所需的字段，避免客户端成为瓶颈。
        frame = flexbuffers.GetRoot(raw).AsMap
        state = {k: frame[k].AsInt for k in
                 ("tick", "ack", "universe_id", "instance_id", "epoch", "player_id", "planet_id")}
        if self.latest is None:
            self.destinations = [d["id"] for d in frame["destinations"].Value
                                 if d["id"] != state["planet_id"]]
        self.latest = state
        return state

    def command(self, kind, seq, args):
        state = self.latest
        scope = state["universe_id"], state["instance_id"], state["epoch"]
        return self.submit(scope, kind, seq, args, 0, kind == "I")


def wait_until(condition):
    end = time.monotonic() + 15
    while not condition():
        if time.monotonic() > end:
            raise TimeoutError("等待旅行或移动确认超时")
        time.sleep(0.02)


async def move(peers, seq):
    for peer in peers:
        await peer.command("I", seq, [1, 0, 0, 0, 0, -1, 0, 0, 0])


async def shutdown(peers):
    await asyncio.gather(*(peer.shutdown() for peer in peers))


def exercise(port, codes, peers):
    for i in range(64):
        peer = LoadPeer(port, codes[min(i, 1)], i + 1)
        peers.append(peer)
        if peer.frames.get(timeout=12) is None:
            raise ConnectionError("登录失败")
        if i % 8:
            target = peer.destinations[i % 8 - 1]
            peer.run(peer.command("V", 1, [1, target]))
            wait_until(lambda: peer.latest["planet_id"] == target)
    assert len({p.latest["player_id"] for p in peers}) == 64
    assert len({p.latest["instance_id"] for p in peers}) == 8
    before = [p.latest["tick"] for p in peers]
    for seq in range(2, 22):
        peers[0].run(move(peers, seq))
        time.sleep(0.1)
    wait_until(lambda: all(p.latest["ack"] >= 2 for p in peers))
    steps = min(p.latest["tick"] - tick for p, tick in zip(peers, before))
    closed = sum(p.closed for p in peers)
    print(f"clients={len(peers)} scenes=8 acknowledged=64 min_steps={steps} closed={closed}")
    assert steps > 0 and closed == 0


if __name__ == "__main__":
    lan_test.exe, lan_test.data, lan_test.poses = sys.argv[1:]
    clients = []
    with lan_test.server(lan_test.data) as server:
        try:
            exercise(*server, clients)
        finally:
            if clients:
                clients[0].run(shutdown(clients))
