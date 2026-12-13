import * as T from '../vendor/three.module.js';

// 同一份 YAML 中的程序化占位装备由两个引擎分别构建；不创建私有美术资源库。
const response=await fetch(new URL('./config/presentation/gear_visual.yaml',import.meta.url));
if(!response.ok)throw Error('装备表现配置缺失');
let definitions=JSON.parse((await response.text()).replace(/^\s*#.*$/gm,''));
const attached=new Set();
export function applyGearVisuals(next){
    const triple=v=>Array.isArray(v)&&v.length===3&&v.every(Number.isFinite);
    if(!Array.isArray(next)||next.length!==definitions.length)throw Error('装备外观数量无效');
    for(const [i,row] of next.entries()){
        const old=definitions[i];
        if(row.visual!==old.visual||row.role!==old.role||row.anchor!==old.anchor||!Array.isArray(row.parts)||row.parts.length!==old.parts.length)
            throw Error('装备标识、挂点和部件布局需与已载入模型一致');
        for(const part of row.parts){
            if(!triple(part.size_m)||part.size_m.some(v=>v<=0)||!triple(part.position_m)||!Number.isFinite(part.rotation_z_rad)||!/^#[0-9a-f]{6}$/i.test(part.color))
                throw Error('装备尺寸、位置、角度或颜色无效');
        }
    }
    definitions=next;
    for(const ref of attached){
        const pieces=ref.deref();
        if(!pieces){attached.delete(ref);continue;}
        pieces.forEach(({group},i)=>group.children.forEach((mesh,j)=>{
            const part=next[i].parts[j];
            mesh.scale.set(...part.size_m);mesh.position.set(...part.position_m);mesh.rotation.z=part.rotation_z_rad;mesh.material.color.set(part.color);
        }));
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
    attached.add(new WeakRef(pieces));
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
