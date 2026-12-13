"""Exercise both WebRTC input channels over seeded loss, delay and packet reordering."""
import asyncio
import os
import random
import sys

from websockets.asyncio.client import connect
from websockets.asyncio.server import serve
from websockets.exceptions import ConnectionClosed

import lan_test


class IcePath(asyncio.DatagramProtocol):
    def __init__(self, endpoint, seed):
        self.server = endpoint
        self.random = random.Random(seed)
        self.client = None
        self.delivered = self.dropped = self.reordered = 0
        self.received = 0
        self.last_sent = {}

    def connection_made(self, transport):
        self.transport = transport

    def datagram_received(self, data, address):
        if address == self.server:
            destination = self.client
        else:
            self.client = address
            destination = self.server
        self.received += 1
        if self.random.random() < .01:
            self.dropped += 1
        elif destination:
            asyncio.get_running_loop().call_later(
                self.random.uniform(.04, .06), self.forward, data, destination, self.received)

    def forward(self, data, destination, sequence):
        if self.transport.is_closing():
            return
        self.transport.sendto(data, destination)
        self.delivered += 1
        # 上下行分别统计实际转发顺序，不能把往返交错算作乱序。
        if sequence < self.last_sent.get(destination, 0):
            self.reordered += 1
        else:
            self.last_sent[destination] = sequence


async def check(port, codes, godot, project, seed, split):
    paths = []

    async def accept(client):
        async with connect(f"ws://127.0.0.1:{port}", proxy=None) as server:
            async def upstream():
                async for msg in client:
                    if isinstance(msg, str):
                        if msg.startswith("ice\n"):
                            continue
                        msg = "\r\n".join(line for line in msg.split("\r\n")
                                           if not line.startswith("a=candidate:"))
                    await server.send(msg)

            async def downstream():
                async for msg in server:
                    if msg.startswith("answer\n"):
                        lines = msg.split("\r\n")
                        candidates = [line.split() for line in lines if line.startswith("a=candidate:")]
                        candidate = next(c for c in candidates if c[2].lower() == "udp" and c[4] == "127.0.0.1")
                        endpoint = (candidate[4], int(candidate[5]))
                        transport, link = await asyncio.get_running_loop().create_datagram_endpoint(
                            lambda: IcePath(endpoint, seed + len(paths)), local_addr=("127.0.0.1", 0))
                        paths.append(link)
                        candidate[5] = str(transport.get_extra_info("sockname")[1])
                        lines = [line for line in lines if not line.startswith("a=candidate:")]
                        lines.insert(next(i for i,v in enumerate(lines) if v.startswith("a=mid:"))+1,
                                     " ".join(candidate))
                        msg = "\r\n".join(lines)
                    await client.send(msg)

            tasks = [asyncio.create_task(f()) for f in (upstream, downstream)]
            try:
                await asyncio.wait(tasks, return_when=asyncio.FIRST_COMPLETED)
            finally:
                for task in tasks:
                    task.cancel()
                for result in await asyncio.gather(*tasks, return_exceptions=True):
                    if isinstance(result, Exception) and not isinstance(result, ConnectionClosed):
                        raise result

    async with serve(accept, "127.0.0.1", 0) as proxy:
        env = dict(os.environ, LAN_PORT=str(proxy.sockets[0].getsockname()[1]),
                   LAN_OWNER=codes[0], LAN_GUEST=codes[1], MOTION_CHANNEL=str(int(split)))
        proc = await asyncio.create_subprocess_exec(
            godot, "--headless", "--path", project, "--script", "res://tests/weak_link_test.gd",
            env=env, stdout=asyncio.subprocess.PIPE, stderr=asyncio.subprocess.STDOUT)
        output = asyncio.create_task(proc.communicate())
        try:
            out, _ = await asyncio.wait_for(asyncio.shield(output), 35)
            print(out.decode(), flush=True)
            # Some isolated Linux runners disallow interface enumeration; a verified
            # loopback ICE path is still available through the server candidate.
            errors=[line for line in out.splitlines() if line.startswith((b"ERROR:",b"SCRIPT ERROR:"))]
            unexpected=[line for line in errors if not any(note in line for note in
                (b"juice: getifaddrs failed",b"juice: Failed to gather local host candidates"))]
            valid = proc.returncode == 0 and b"WEAK_LINK_OK" in out.splitlines() and not unexpected
        except TimeoutError:
            valid = False
        finally:
            if proc.returncode is None:
                proc.kill()
                await proc.wait()
                print((await output)[0].decode()[-3000:],flush=True)
            for path in paths:
                path.transport.close()
        counts = [(path.delivered, path.dropped, path.reordered) for path in paths]
        valid = valid and len(paths) == 2 and all(all(row) for row in counts)
        print(f"seed={seed} channel={'motion' if split else 'control'} "
              f"paths(delivered,dropped,reordered)={counts} pass={valid}", flush=True)
        return valid


if __name__ == "__main__":
    lan_test.exe, data, lan_test.poses, engine, project = sys.argv[1:6]
    # 两端和代理均在 Linux 本机，禁止服务端启用面向 Windows 客户端的虚拟网卡候选。
    os.environ.pop("WSL_DISTRO_NAME", None)
    os.environ.pop("NAUTILUS_STUN_URL", None)
    success = True
    for seed in (11, 37, 83):
        for split in (False, True):
            with lan_test.server(data) as args:
                success &= asyncio.run(check(*args, engine, project, seed, split))
    sys.exit(0 if success else 1)
