"""与本机权威宿主通信。游戏连接和浏览器均无权直接访问该通道。"""
import os
import socket
import struct


class Conflict(ValueError):
    pass


class Session:
    def __init__(self, port):
        self.port = port

    def _call(self, message):
        uid = os.geteuid()
        with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as sock:
            sock.settimeout(8)
            sock.connect(f"\0nautilus-admin-{uid}-{self.port}")
            credentials = sock.getsockopt(socket.SOL_SOCKET, socket.SO_PEERCRED, 12)
            if struct.unpack("3i", credentials)[1] != uid:
                raise PermissionError("管理工具必须与游戏服务端使用同一个系统账户")
            sock.sendall(message)
            sock.shutdown(socket.SHUT_WR)
            with sock.makefile("rb") as stream:
                reply = stream.read(1024 * 1024).decode()
        header, _, body = reply.partition("\n")
        code, _, result = header.partition(" ")
        if code == "conflict":
            raise Conflict(result)
        if code != "ok":
            raise ValueError(result or "游戏服务端未返回有效结果")
        return int(result), body

    def snapshot(self):
        revision, body = self._call(b"snapshot")
        documents = {}
        for line in body.splitlines():
            key, data = line.split(" ", 1)
            documents[key] = bytes.fromhex(data).decode("utf-8")
        return revision, documents

    def submit(self, path, source, revision, *, validate=False):
        operation = "validate" if validate else "apply"
        return self._call(f"{operation} {revision} {path}\n{source}".encode())[0]
