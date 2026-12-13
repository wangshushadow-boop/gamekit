import {unzlibSync} from 'fflate';
import {Builder,ByteBuffer} from 'flatbuffers';
import {toObject} from 'flatbuffers/mjs/flexbuffers.js';
import {Packet} from './generated/nautilus/net/packet';
import {Payload} from './generated/nautilus/net/payload';
import {Login} from './generated/nautilus/net/login';
import {Scope} from './generated/nautilus/net/scope';
import {Command} from './generated/nautilus/net/command';
import {Operation} from './generated/nautilus/net/operation';
import {Motion} from './generated/nautilus/net/motion';
import {WorldFrame} from './generated/nautilus/net/world-frame';
import {FrameAck} from './generated/nautilus/net/frame-ack';
import {Fragment} from './generated/nautilus/net/fragment';

// 游戏的常用编号保留数值类型，超过 JS 精度的编号用十进制文本往返。
function wireInteger(value:bigint){
    const number=Number(value);
    return Number.isSafeInteger(number)?number:value.toString();
}
function normalizeIntegers(value:any):any{
    if(typeof value==='bigint')return wireInteger(value);
    if(value && typeof value==='object'){
        for(const key of Object.keys(value))value[key]=normalizeIntegers(value[key]);
    }
    return value;
}

const version=6;
function finish(b:Builder,type:Payload,body:number){
    Packet.finishPacketBuffer(b,Packet.createPacket(b,version,type,body));
    return b.asUint8Array();
}
export function connectWorld(url:URL,ticket:string,key:string,onFrame,onMotion,onFailure,ice:RTCConfiguration={}){
    const ws=new WebSocket(url);
    const pc=new RTCPeerConnection(ice);
    const reliable=pc.createDataChannel('control',{negotiated:true,id:0});
    const fast=pc.createDataChannel('motion',{negotiated:true,id:1,ordered:false,maxRetransmits:0});
    let assembly:Uint8Array|null=null,offset=0,closed=false;
    const fail=(reason:string)=>{if(!closed)onFailure(reason);};
    function read(bytes:Uint8Array,chunkAllowed:boolean,isMotion:boolean){
        const bb=new ByteBuffer(bytes);
        if(!Packet.bufferHasIdentifier(bb))throw Error('协议标识不匹配');
        const p=Packet.getRootAsPacket(bb);
        if(p.version()!==version)throw Error('协议版本不匹配');
        if(p.bodyType()===Payload.Fragment && chunkAllowed && !isMotion){
            const part=p.body(new Fragment()),data=part.bytesArray(),total=part.total();
            if(total>1048576||!data?.length||part.offset()!==offset||offset+data.length>total)throw Error('快照分片无效');
            assembly??=new Uint8Array(total);
            if(total!==assembly.length)throw Error('快照长度变化');
            assembly.set(data,offset);offset+=data.length;
            if(offset===total){const complete=assembly;assembly=null;offset=0;read(complete,false,false);}
        }else if(p.bodyType()===Payload.WorldFrame && !isMotion){
            const frame=p.body(new WorldFrame()),size=frame.uncompressedSize();
            if(!size||size>1048576)throw Error('快照长度无效');
            const data=unzlibSync(frame.stateArray(),{out:new Uint8Array(size)});
            if(data.length!==size)throw Error('快照长度不符');
            const world=normalizeIntegers(toObject(data.buffer));
            onFrame(world);
            const ack=new Builder(64);
            reliable.send(finish(ack,Payload.FrameAck,FrameAck.createFrameAck(ack,BigInt(world.tick))));
        }else if(p.bodyType()===Payload.Motion && isMotion){
            const m=p.body(new Motion()),scope=m.scope();
            const vec=v=>[v.x(),v.y(),v.z()];
            onMotion({universe_id:wireInteger(scope.universe()),instance_id:wireInteger(scope.instance()),epoch:wireInteger(scope.epoch()),
                tick:Number(m.tick()),motion:[wireInteger(m.actor()),vec(m.position()),vec(m.facing()),vec(m.foot()),
                m.height(),Number(m.movementAck()),Number(m.reliableAck())]});
        }else throw Error('消息通道错误');
    }
    for(const channel of [reliable,fast]){
        channel.binaryType='arraybuffer';
        channel.onmessage=e=>{try{read(new Uint8Array(e.data),true,channel===fast);}catch(error){fail(String(error));}};
        channel.onclose=()=>fail('数据通道已断开');
    }
    ws.onopen=()=>{const b=new Builder(256);ws.send(finish(b,Payload.Login,Login.createLogin(b,b.createString(ticket),b.createString(key))));};
    pc.onicecandidate=e=>{if(e.candidate&&ws.readyState===WebSocket.OPEN)ws.send('ice\n'+e.candidate.candidate);};
    ws.onmessage=async e=>{
        try{
            if(e.data==='ready'){
                const offer=await pc.createOffer();
                ws.send('offer\n'+offer.sdp);
                await pc.setLocalDescription(offer);
            }else if(e.data.startsWith('answer\n'))await pc.setRemoteDescription({type:'answer',sdp:e.data.slice(7)});
            else throw Error('信令无效');
        }catch(error){fail(String(error));}
    };
    ws.onclose=()=>fail('连接已断开');
    return {
        send(state,seq:number,kind:string,args:string,serial:number,continuous:boolean){
            const channel=continuous?fast:reliable;
            if(channel.readyState!=='open'){fail('发送通道已关闭');return;}
            const b=new Builder(256),values=args.trim()?args.trim().split(/\s+/):[];
            const axes=(kind==='I'||kind==='A')?values.splice(0,6).map(Number):[];
            const floats=Command.createAxesVector(b,axes),ints=Command.createArgumentsVector(b,values.map(BigInt));
            const scope=Scope.createScope(b,BigInt(state.universe_id),BigInt(state.instanceId),BigInt(state.epoch));
            const cmd=Command.createCommand(b,scope,BigInt(seq),Operation[kind],BigInt(serial),floats,ints);
            channel.send(finish(b,Payload.Command,cmd));
        },
        close(){closed=true;pc.close();ws.close();}
    };
}
