import {InputBindings,parse} from '../common/input/bindings.mjs';
import {parseInput} from './input.mjs';
import {parseCameraConfig} from './planet-lod.mjs';

function parsePresentation(text){
    const doc=parse(text);
    const {assets,equipment,buildings}=doc;
    if(doc.schema_version!==1||!assets?.bindings||!assets.scene_assets||!Array.isArray(equipment)||!equipment.length)
        throw Error('表现配置版本或结构无效');
    if(!buildings||Array.isArray(buildings)||!Object.keys(buildings).length||
        Object.entries(buildings).some(([id,visual])=>!/^[1-9][0-9]{0,9}$/.test(id)||Number(id)>2147483647||
            !['bench','cabin','warehouse','farmland','furnace'].includes(visual)))
        throw Error('建筑编号或外观预设无效');
    const vector=(v,n)=>Array.isArray(v)&&v.length===n&&v.every(Number.isFinite);
    for(const row of Object.values(assets.bindings)){
        if(!Number.isFinite(row.height_m)||row.height_m<=0||!Number.isFinite(row.rotation_rad))throw Error('模型尺寸或朝向无效');
        const rig=row.rig;
        if(rig&&(!vector(rig.grip_offset_m,3)||!vector(rig.grip_quaternion,4)||!rig.grip_quaternion.some(v=>v!==0)))
            throw Error('握点坐标或四元数无效');
    }
    for(const row of equipment){
        if(!row.visual||!row.anchor||!Array.isArray(row.parts)||!row.parts.length)throw Error('装备标识、挂点或部件无效');
        for(const part of row.parts){
            if(!vector(part.size_m,3)||part.size_m.some(v=>v<=0)||!vector(part.position_m,3)||
                !Number.isFinite(part.rotation_z_rad)||!/^#[0-9a-f]{6}$/i.test(part.color))
                throw Error('装备尺寸、位置、角度或颜色无效');
        }
    }
    return doc;
}

const decoder=new TextDecoder('utf-8',{fatal:true});
function decode(hex){
    if(typeof hex!=='string'||hex.length%2||!/^[0-9a-f]+$/i.test(hex))throw Error('配置编码无效');
    const bytes=new Uint8Array(hex.length/2);
    for(let i=0;i<bytes.length;i++)bytes[i]=parseInt(hex.slice(i*2,i*2+2),16);
    return decoder.decode(bytes);
}

// 初次登录与迟加入共用全量包。增量只解析网页使用的变更文档，整包通过才交给渲染和输入。
export function readLiveRules({rules_revision:revision,live_rules:files},previous){
    if(previous&&(!files||revision<=previous.revision))return previous;
    if(!files||!Number.isSafeInteger(revision)||revision<1)throw Error('缺少有效的客户端配置版本');
    function read(name,parseFile,current){
        if(!Object.hasOwn(files,name)){
            if(current)return current;
            throw Error('服务器未发送 '+name);
        }
        try{return parseFile(decode(files[name]));}
        catch(error){throw Error(name+' 配置无效：'+error.message);}
    }
    return {
        revision,
        bindings:read('config/input.yaml',text=>new InputBindings(parseInput(text),'nautilus.input'),previous?.bindings),
        camera:read('threejs/camera.yaml',parseCameraConfig,previous?.camera),
        presentation:read('config/presentation.yaml',parsePresentation,previous?.presentation)
    };
}
