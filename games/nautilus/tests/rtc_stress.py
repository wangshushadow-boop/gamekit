"""本机 WebRTC 满连接压测，命令和指标见 docs/scene-stress.md。"""
import asyncio
import multiprocessing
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
                 ("tick", "ack", "universe_id", "instance_id", "epoch", "player_id", "planet_id", "scene_kind", "online_count")}
        if self.latest is None:
            routes = frame["routes"].Value
            # 从服务端目录选择不同实例，同一公共星球的两条线和同一副本的两份运行状态都要覆盖。
            self.routes = [(0, r["instance_id"]) for r in routes]
            public = {r["planet_id"] for r in routes}
            self.routes.extend((d["id"], 0) for d in frame["destinations"].Value
                               if d["id"] != state["planet_id"] and d["id"] not in public)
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


def exercise(shard, port, codes, ready, finished, results):
    # 每个进程独立执行 ICE、SCTP 和解包，避免单个 Python 事件循环积压所有客户端的回执。
    peers = []
    try:
        for n in range(8):
            profile = n * 8 + shard + 1
            peer = LoadPeer(port, codes[0 if profile == 1 else 1], profile)
            peers.append(peer)
            if peer.frames.get(timeout=12) is None:
                raise ConnectionError("登录失败")
            if shard:
                planet, instance = peer.routes[shard - 1]
                peer.run(peer.command("V", 1, [peer.latest["universe_id"], planet, instance]))
                wait_until(lambda: peer.latest["epoch"] == 2)
                assert peer.latest["instance_id" if instance else "planet_id"] == (instance or planet)
        ready.wait(60)
        wait_until(lambda: all(p.latest["online_count"] == 8 for p in peers))
        before = [p.latest["tick"] for p in peers]
        for seq in range(2, 22):
            peers[0].run(move(peers, seq))
            time.sleep(0.1)
        wait_until(lambda: all(p.latest["ack"] >= 2 for p in peers))
        # 最后一个进程完成确认前，所有 64 个连接都必须保持在线。
        finished.wait(30)
        results.put([(p.latest["player_id"], p.latest["instance_id"], p.latest["tick"] - tick,
                      p.latest["ack"], p.closed, p.latest["scene_kind"], p.latest["online_count"]) for p, tick in zip(peers, before)])
    except BaseException:
        ready.abort()
        finished.abort()
        raise
    finally:
        if peers:
            peers[0].run(shutdown(peers))


def run(port, codes):
    # Peer 已启动后台线程，必须使用 spawn，不能继承父进程事件循环。
    ctx = multiprocessing.get_context("spawn")
    ready, finished = ctx.Barrier(8), ctx.Barrier(8)
    results = ctx.Queue()
    workers = []
    try:
        for shard in range(8):
            worker = ctx.Process(target=exercise, args=(shard, port, codes, ready, finished, results))
            worker.start()
            workers.append(worker)
        deadline = time.monotonic() + 180
        for worker in workers:
            worker.join(max(0, deadline - time.monotonic()))
            if worker.exitcode != 0:
                raise RuntimeError(f"客户端进程 {worker.pid} 失败或超时")
        rows = [row for _ in workers for row in results.get(timeout=3)]
    finally:
        for worker in workers:
            if worker.is_alive():
                worker.terminate()
            worker.join()
        results.close()
    assert len(rows) == len({row[0] for row in rows}) == 64
    assert len({row[1] for row in rows}) == 8
    assert {row[5] for row in rows} == {0, 1, 2, 3} and all(row[6] == 8 for row in rows)
    steps = min(row[2] for row in rows)
    acknowledged = sum(row[3] >= 2 for row in rows)
    closed = sum(row[4] for row in rows)
    print(f"clients={len(rows)} instances=8 kinds=4 acknowledged={acknowledged} min_steps={steps} closed={closed}")
    assert steps > 0 and acknowledged == 64 and closed == 0


if __name__ == "__main__":
    lan_test.exe, lan_test.data, lan_test.poses = sys.argv[1:]
    with lan_test.server(lan_test.data) as server:
        run(*server)
