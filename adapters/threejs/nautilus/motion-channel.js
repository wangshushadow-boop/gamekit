// 可靠连接持有会话。只有收到权威 UDP 回包后才把移动切到无重传通道。
export function motionChannel(ws,key,onPose){
    const pc=new RTCPeerConnection({iceServers:[]});
    const ch=pc.createDataChannel('motion',{ordered:false,maxRetransmits:0});
    let last=-Infinity,closed=false,ready=false;
    const candidates=[],waiting=[];
    const signal=msg=>{if(!closed&&ws.readyState===WebSocket.OPEN)ws.send(JSON.stringify(msg));};
    pc.onicecandidate=({candidate:c})=>{
        if(!c)return;
        const msg={ice:[c.sdpMid,c.sdpMLineIndex,c.candidate]};
        if(ready)signal(msg);else candidates.push(msg);
    };
    ch.binaryType='arraybuffer';
    ch.onmessage=({data})=>{
        const packet=JSON.parse(typeof data==='string'?data:new TextDecoder().decode(data));
        last=performance.now();
        if(packet.motion)onPose(packet);
    };
    const probe=setInterval(()=>{
        if(ch.readyState==='open'&&performance.now()-last>=400)ch.send(key+' ?');
    },250);
    function close(){closed=true;clearInterval(probe);ch.close();pc.close();}
    (async()=>{
        const offer=await pc.createOffer();
        await pc.setLocalDescription(offer);
        signal({offer:offer.sdp});ready=true;candidates.forEach(signal);
    })().catch(close);
    return {close,
        async signal(msg){
            if(closed)return;
            if(msg.answer){
                await pc.setRemoteDescription({type:'answer',sdp:msg.answer});
                for(const candidate of waiting.splice(0))await pc.addIceCandidate(candidate);
            }else if(msg.ice){
                const [sdpMid,sdpMLineIndex,candidate]=msg.ice;
                const value={sdpMid,sdpMLineIndex,candidate};
                if(pc.remoteDescription)await pc.addIceCandidate(value);else waiting.push(value);
            }
        },
        send(line){
            if(ch.readyState!=='open'||performance.now()-last>500||ch.bufferedAmount>8192)return false;
            ch.send(key+' '+line);return true;
        }
    };
}
