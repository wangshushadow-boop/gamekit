import * as T from '../vendor/three.module.js';

const box=new T.BoxGeometry(1,1,1);
export function attachTool(actor){
    const tool=new T.Group();tool.name='main-hand-tool';
    function part(color,position,scale){
        const mesh=new T.Mesh(box,new T.MeshStandardMaterial({color,roughness:.91}));
        mesh.position.set(...position);mesh.scale.set(...scale);tool.add(mesh);return mesh;
    }
    part(0xa97143,[0,0,0],[.065,.53,.065]);
    const head=part(0xa1aaa0,[.085,.205,0],[.22,.15,.08]);
    actor.equipMainHand(tool);
    return {tool,head};
}
export function setToolAppearance(head,steel){
    head.material.color.setHex(steel?0xbccce1:0xa1aaa0);
}
