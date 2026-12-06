"""通过有序重传链路模型连接真实 TCP 服务端和两个 Godot 会话。参数同 lan_test.py。"""
import asyncio
import os
import random
import sys

import lan_test


class DatagramLink(asyncio.DatagramProtocol):
    """一个代理对应一个玩家。延迟独立采样，丢弃的数据报不重传。"""
    def __init__(self, port, seed):
        self.server = ("127.0.0.1", port)
        self.random = random.Random(seed)
        self.client = None
        self.dropped = self.delivered = 0

    def connection_made(self, transport):
        self.transport = transport

    def datagram_received(self, data, address):
        if address == self.server:
            destination = self.client
        else:
            self.client = address
            destination = self.server
        if self.random.random() < .01:
            self.dropped += 1
        elif destination:
            self.delivered += 1
            asyncio.get_running_loop().call_later(self.random.uniform(.04, .06), self.transport.sendto, data, destination)


async def check(port, codes, godot, project, seed, split):
    segments = lost = connections = 0

    async def pipe(reader, writer, rng):
        nonlocal segments, lost
        queue = asyncio.Queue(maxsize=4096)

        async def receive():
            nonlocal segments, lost
            clock = asyncio.get_running_loop().time
            while chunk := await reader.read(65536):
                for offset in range(0, len(chunk), 1460):
                    segments += 1
                    # 每方向 50 ms 基础延迟，均匀 ±10 ms。模拟丢段等待一个 RTT 后重传。
                    delay = rng.uniform(.04, .06)
                    while rng.random() < .01:
                        lost += 1
                        delay += .1
                    await queue.put((clock() + delay, chunk[offset:offset + 1460]))
            await queue.put(None)

        async def deliver():
            while item := await queue.get():
                due, chunk = item
                await asyncio.sleep(max(0, due - asyncio.get_running_loop().time()))
                writer.write(chunk)
                await writer.drain()

        try:
            await asyncio.gather(receive(), deliver())
        except (ConnectionError, asyncio.CancelledError):
            pass
        finally:
            writer.close()

    async def accept(reader, writer):
        nonlocal connections
        connections += 1
        c = connections
        upstream, downstream = await asyncio.open_connection("127.0.0.1", port)
        await asyncio.gather(pipe(reader, downstream, random.Random(seed + c * 2)),
                             pipe(upstream, writer, random.Random(seed + c * 2 + 1)))

    async with await asyncio.start_server(accept, "127.0.0.1", 0) as proxy:
        env = dict(os.environ, LAN_PORT=str(proxy.sockets[0].getsockname()[1]),
                   LAN_OWNER=codes[0], LAN_GUEST=codes[1])
        links = []
        if split:
            for i in range(2):
                transport, link = await asyncio.get_running_loop().create_datagram_endpoint(
                    lambda: DatagramLink(port, seed + i), local_addr=("127.0.0.1", 0))
                env["MOTION_PORT_" + str(i)] = str(transport.get_extra_info("sockname")[1])
                links.append(link)
        proc = await asyncio.create_subprocess_exec(godot, "--headless", "--path", project,
                                                   "--script", "res://lan/weak_link_test.gd", env=env,
                                                   stdout=asyncio.subprocess.PIPE,
                                                   stderr=asyncio.subprocess.STDOUT)
        try:
            output, _ = await asyncio.wait_for(proc.communicate(), 30)
        finally:
            for link in links:link.transport.close()
            if proc.returncode is None:
                proc.kill()
                await proc.wait()
        print("UDP" if split else "TCP",[(link.delivered, link.dropped) for link in links],output.decode()[:2000], f"seed={seed} segments={segments} retransmissions={lost}", flush=True)
        assert proc.returncode == 0 and lost and b"ERROR" not in output


if __name__ == "__main__":
    lan_test.exe, data, lan_test.poses, engine, project = sys.argv[1:6]
    for seed in (11, 37, 83):
        for split in (False, True):
            with lan_test.server(data) as args:
                asyncio.run(check(*args, engine, project, seed, split))
