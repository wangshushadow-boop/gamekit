import * as T from '../vendor/three.module.js';

// 同一份 YAML 中的程序化占位装备由两个引擎分别构建；不创建私有美术资源库。
const response=await fetch(new URL('./config/presentation.yaml',import.meta.url));
if(!response.ok)throw Error('表现配置缺失');
const presentation=JSON.parse((await response.text()).replace(/^\s*#.*$/gm,''));
const {assets,equipment:definitions}=presentation;
export const buildingVisuals=presentation.buildings;
if(!buildingVisuals||Array.isArray(buildingVisuals)||!Object.keys(buildingVisuals).length||
    Object.entries(buildingVisuals).some(([id,visual])=>!/^[1-9][0-9]{0,9}$/.test(id)||Number(id)>2147483647||
        !['bench','cabin','warehouse','farmland','furnace'].includes(visual)))
    throw Error('建筑编号或外观预设无效');
// 模型和动画已按 assets 生成 art/catalog.json，装备部件直接从同一份配置创建。
if(presentation.schema_version!==1||!assets?.bindings||!assets.scene_assets||!Array.isArray(definitions)||!definitions.length)
    throw Error('表现配置版本或结构无效');
const triple=v=>Array.isArray(v)&&v.length===3&&v.every(Number.isFinite);
for(const row of definitions){
    if(!row.visual||!row.anchor||!Array.isArray(row.parts)||!row.parts.length)throw Error('装备标识、挂点或部件无效');
    for(const part of row.parts){
        if(!triple(part.size_m)||part.size_m.some(v=>v<=0)||!triple(part.position_m)||!Number.isFinite(part.rotation_z_rad)||!/^#[0-9a-f]{6}$/i.test(part.color))
            throw Error('装备尺寸、位置、角度或颜色无效');
    }
}
const box=new T.BoxGeometry(1,1,1);
const boneNames={off_hand:['handl'],head:['head'],chest:['chest','spine03','spine'],leg_l:['upperlegl','thighl'],leg_r:['upperlegr','thighr'],foot_l:['footl'],foot_r:['footr']};
const normalized=n=>n.toLowerCase().replace(/[^a-z0-9]/g,'');
export function attachTool(actor){
    const root=actor.object,tool=new T.Group();tool.name='main-hand-tool';
    actor.equipMainHand(tool);
    const pieces=[];
    function socket(anchor){
        let found=null;
        root.traverse(node=>{if(!found&&node.isBone&&boneNames[anchor]?.includes(normalized(node.name)))found=node;});
        return found;
    }
    for(const row of definitions){
        const group=new T.Group();
        for(const part of row.parts){
            const mesh=new T.Mesh(box,new T.MeshStandardMaterial({color:part.color,roughness:.91}));
            mesh.position.set(...part.position_m);mesh.scale.set(...part.size_m);mesh.rotation.z=part.rotation_z_rad;group.add(mesh);
        }
        const anchor=row.role==='bow'?'off_hand':row.anchor;
        if(anchor==='main_hand')tool.add(group);
        else if(anchor==='off_hand'){
            const bone=socket(anchor);
            if(bone){
                root.updateMatrixWorld(true);
                const scale=bone.getWorldScale(new T.Vector3()),rootScale=root.getWorldScale(new T.Vector3());
                group.scale.set(rootScale.x/scale.x,rootScale.y/scale.y,rootScale.z/scale.z);
                bone.add(group);
            }else{group.position.set(.55,.82,0);root.add(group);}
        }else{
            // 先建立根坐标下的装备外观，再保持当前变换挂入对应骨骼。
            root.add(group);const bone=socket(anchor);
            if(bone){root.updateMatrixWorld(true);bone.attach(group);}
        }
        pieces.push({visual:row.visual,role:row.role,anchor,group});
    }
    let previous=null;
    function update(visuals){
        const key=JSON.stringify(visuals);if(previous===key)return;previous=key;
        const active=new Set(visuals);
        // 可见装备列表已由 C++ 的占用规则过滤，不按武器类别再次推断。
        for(const {visual,group} of pieces)group.visible=active.has(visual);
    }
    update(['tool']);
    function socketFor(visual,kind){
        if(kind===0)return pieces.some(p=>p.visual===visual&&p.group.parent===tool)?tool:null;
        const piece=pieces.find(p=>p.visual===visual&&(kind===2?p.role==='bow':p.anchor==='off_hand'&&p.role!=='bow'));
        return piece?.group.parent?.isBone?piece.group:null;
    }
    return {tool,update,socketFor};
}
