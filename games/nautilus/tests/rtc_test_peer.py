"""Loopback WebRTC client for the server's gameplay regression fixtures."""
import asyncio
from pathlib import Path
import queue
import subprocess
import sys
import tempfile
import threading
import zlib
from unittest.mock import patch

import flatbuffers
from flatbuffers import flexbuffers
from aiortc import RTCConfiguration, RTCPeerConnection, RTCSessionDescription
from websockets.asyncio.client import connect

bindings = tempfile.TemporaryDirectory()
schema = Path(__file__).resolve().parents[1] / "network/game.fbs"
subprocess.run(["flatc","--python","--gen-object-api","-o",bindings.name,schema],check=True)
sys.path.insert(0,bindings.name)
from nautilus.net import Command, Fragment, FrameAck, Login, Motion, Operation, Packet, Payload, Scope, WorldFrame

loop = asyncio.new_event_loop()
threading.Thread(target=loop.run_forever,daemon=True).start()


def encode(kind, body):
    p = Packet.PacketT()
    p.version, p.bodyType, p.body = 4, kind, body
    builder = flatbuffers.Builder(256)
    builder.Finish(p.Pack(builder),file_identifier=b"NAUT")
    return bytes(builder.Output())


class Peer:
    decode_frame = staticmethod(flexbuffers.Loads)

    def __init__(self,port,ticket,profile):
        self.frames,self.samples=queue.Queue(),queue.Queue()
        self.parts=bytearray()
        self.closed=False
        self.run(self.open(port,ticket,profile))

    def run(self,task):
        return asyncio.run_coroutine_threadsafe(task,loop).result(timeout=10)

    async def open(self,port,ticket,profile):
        self.ws=await connect(f"ws://127.0.0.1:{port}",proxy=None)
        self.pc=RTCPeerConnection(RTCConfiguration(iceServers=[]))
        self.control=self.pc.createDataChannel("control",negotiated=True,id=0)
        self.motion=self.pc.createDataChannel("motion",negotiated=True,id=1,ordered=False,maxRetransmits=0)
        for channel in (self.control,self.motion):
            channel.on("message", self.receive)
            channel.on("close", self.disconnected)
        login=Login.LoginT()
        login.ticket,login.credential=ticket,f"{profile:064x}"
        await self.ws.send(encode(Payload.Payload.Login,login))
        try:
            if await self.ws.recv()!="ready":raise RuntimeError("signaling refused")
            # Fixtures bind only to loopback. The ICE, DTLS and SCTP stacks run normally.
            with patch("aioice.ice.get_host_addresses",return_value=["127.0.0.1"]):
                await self.pc.setLocalDescription(await self.pc.createOffer())
            await self.ws.send("offer\n"+self.pc.localDescription.sdp)
            answer=await self.ws.recv()
            await self.pc.setRemoteDescription(RTCSessionDescription(answer.removeprefix("answer\n"),"answer"))
            self.monitor=asyncio.create_task(self.watch())
        except Exception:
            self.disconnected()
            await self.pc.close()
            await self.ws.close()
            raise

    async def watch(self):
        await self.ws.wait_closed()
        self.disconnected()

    def disconnected(self):
        if not self.closed:
            self.closed=True
            self.frames.put(None)
            self.samples.put(None)

    def receive(self,data):
        p=Packet.PacketT.InitFromPackedBuf(data)
        body=p.body
        if isinstance(body,Fragment.FragmentT):
            assert len(self.parts)==body.offset and body.total<=1048576
            self.parts.extend(body.bytes)
            if len(self.parts)==body.total:
                packet=bytes(self.parts)
                self.parts.clear()
                self.receive(packet)
        elif isinstance(body,Motion.MotionT):
            self.samples.put({"tick":body.tick,"motion":[body.actor,body.movementAck]})
        elif isinstance(body,WorldFrame.WorldFrameT):
            raw=zlib.decompress(bytes(body.state))
            assert len(raw)==body.uncompressedSize
            frame=self.decode_frame(raw)
            ack=FrameAck.FrameAckT()
            ack.tick=frame["tick"]
            self.control.send(encode(Payload.Payload.FrameAck,ack))
            self.frames.put(frame)

    async def submit(self,scope,kind,seq,args,asset,fast):
        cmd=Command.CommandT()
        cmd.scope=Scope.ScopeT()
        cmd.scope.universe,cmd.scope.instance,cmd.scope.epoch=scope
        cmd.operation,cmd.sequence,cmd.assetSerial=getattr(Operation.Operation,kind),seq,asset
        if kind in ("I","A"):
            cmd.axes=list(map(float,args[:6]))
            args=args[6:]
        if kind=="T":cmd.rulePath,cmd.ruleData=args
        else:cmd.arguments=list(map(int,args))
        data=encode(Payload.Payload.Command,cmd)
        channel=self.motion if fast else self.control
        if len(data)<=8192:channel.send(data)
        else:
            for offset in range(0,len(data),8192):
                part=Fragment.FragmentT()
                part.total,part.offset,part.bytes=len(data),offset,data[offset:offset+8192]
                channel.send(encode(Payload.Payload.Fragment,part))

    async def shutdown(self):
        await self.pc.close()
        await self.ws.close()

    def close(self):
        self.run(self.shutdown())
