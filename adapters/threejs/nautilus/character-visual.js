import * as T from '../vendor/three.module.js';

// 同一份 YAML 中的程序化占位装备由两个引擎分别构建；不创建私有美术资源库。
const response=await fetch(new URL('./config/gear_visual.yaml',import.meta.url));
if(!response.ok)throw Error('装备表现配置缺失');
const definitions=JSON.parse((await response.text()).replace(/^\s*#.*$/gm,''));
const box=new T.BoxGeometry(1,1,1);
const boneNames={off_hand:['handslotl'],head:['head'],chest:['chest','spine2','spine'],leg_l:['upperlegl','thighl'],leg_r:['upperlegr','thighr'],foot_l:['footl'],foot_r:['footr']};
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
        if(row.anchor==='main_hand')tool.add(group);
        else if(row.anchor==='off_hand'){
            const bone=socket(row.anchor);
            if(bone){
                root.updateMatrixWorld(true);
                const scale=bone.getWorldScale(new T.Vector3()),rootScale=root.getWorldScale(new T.Vector3());
                group.scale.set(rootScale.x/scale.x,rootScale.y/scale.y,rootScale.z/scale.z);
                bone.add(group);
            }else{group.position.set(.55,.82,0);root.add(group);}
        }else{
            // 先建立根坐标下的装备外观，再保持当前变换挂入对应骨骼。
            root.add(group);const bone=socket(row.anchor);
            if(bone){root.updateMatrixWorld(true);bone.attach(group);}
        }
        pieces.push({gear:row.gear,group});
    }
    let previous=-1;
    function update(mask){if(previous===mask)return;previous=mask;
        for(const {gear,group} of pieces)group.visible=!!(mask&(1<<gear));}
    update(1);
    return {tool,update};
}
