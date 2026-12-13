// 一条连接只保留一个待确认资产请求或旅行。角色档案和世界共同确定持久化键。
export class SessionRequests {
    travel=0;
    pending=null;
    notice='';
    blocked=false;
    constructor(profile,transmit){
        this.profile=profile;
        this.transmit=transmit;
    }
    receive(packet){
        this.high=packet.asset_seq;
        if(packet.destinations){
            this.commands=new Set(packet.asset_commands);
            this.actions=new Set(packet.world_asset_actions);
        }
        if(!this.key){
            this.world=String(packet.world_id);
            this.key=this.profile+'.'+this.world+'.pending';
            this.restore(packet.epoch);
        }
        if(this.travel && packet.reliable_ack>=this.travel)this.travel=0;
        // 过期拒绝不占用资产流水号，必须同时匹配本次连接的命令号。
        if(this.pending && packet.asset_reply_serial===this.pending.serial &&
           packet.asset_reply_command===this.pending.command){
            this.pending=null;
            try{
                localStorage.removeItem(this.key);
                this.notice='资产事务结果 '+packet.asset_reply_result;
            }catch{
                this.blocked=true;
                this.notice='事务已确认，但待确认档案清理失败';
            }
        }
    }
    restore(epoch){
        try{
            const raw=localStorage.getItem(this.key);
            if(raw===null)return;
            const record=JSON.parse(raw);
            const validId=id=>Number.isSafeInteger(id)&&id>0;
            if(record.worldId!==this.world||!validId(record.universeId)||!validId(record.instanceId)||
               !validId(record.serial)||record.serial>this.high+1||!this.commands.has(record.kind)||
               typeof record.args!=='string')throw Error('待确认请求无效');
            this.publish(record,epoch);
        }catch(error){
            this.blocked=true;
            this.notice='无法恢复待确认档案：'+error.message;
        }
    }
    publish(record,epoch){
        // 跨实例恢复时只允许查原地址的回执，绝不把旧参数套到当前实例。
        const origin={universe_id:record.universeId,instanceId:record.instanceId,epoch};
        const command=this.transmit(origin,record.kind,record.args,record.serial);
        this.pending={serial:record.serial,command};
    }
    send(state,kind,args,continuous){
        const asset=this.commands.has(kind);
        if(asset||kind==='V'){
            if(this.travel)return '正在切换场景';
            if(this.pending)return '等待上次资产事务确认';
        }
        if(asset){
            if(this.blocked)return this.notice;
            const record={worldId:this.world,universeId:state.universe_id,instanceId:state.instanceId,
                serial:this.high+1,kind,args};
            try{localStorage.setItem(this.key,JSON.stringify(record));}
            catch{return '无法持久化待确认事务，未发送';}
            this.publish(record,state.epoch);
        }else{
            const seq=this.transmit(state,kind,args,0,continuous);
            if(kind==='V')this.travel=seq;
        }
    }
}
