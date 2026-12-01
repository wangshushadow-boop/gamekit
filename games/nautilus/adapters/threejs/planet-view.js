import * as T from '../vendor/three.module.js';

// 颜色与装饰属于表现层；地形高度和水域分类全部由 C++ 生成。
export const styles=['旧版家园','森林','海洋','沙漠','冰雪'];
const palettes=[
    [0xa9cc78,0x80bfda,0x6eb8d5,0x8a9980],
    [0x9dca77,0x76b8d9,0x65b6d3,0x859e78],
    [0xc1d99a,0x5baecf,0x82cee1,0x9cad8f],
    [0xe6c28a,0x79b9b5,0x65b7b4,0xbc8b66],
    [0xe1edf0,0x729dca,0x91c5df,0xb4c9df]
];
export function terrainView(data,radius,style){
    const {width:w,height:h,heights,surfaces}=data,positions=[],colors=[],indices=[];
    const palette=palettes[style].map(c=>new T.Color(c));
    for(let y=0;y<h;y++)for(let x=0;x<w;x++){
        const theta=y*Math.PI/(h-1),phi=(x%(w-1))*2*Math.PI/(w-1),r=radius+heights[y*w+x];
        const s=Math.sin(theta);
        positions.push(r*s*Math.cos(phi),r*Math.cos(theta),r*s*Math.sin(phi));
        const c=palette[surfaces[y*w+x]];colors.push(c.r,c.g,c.b);
        if(y<h-1&&x<w-1){const k=y*w+x;indices.push(k,k+1,k+w,k+1,k+w+1,k+w);}
    }
    const geometry=new T.BufferGeometry();
    geometry.setAttribute('position',new T.Float32BufferAttribute(positions,3));geometry.setAttribute('color',new T.Float32BufferAttribute(colors,3));
    geometry.setIndex(indices);geometry.computeVertexNormals();
    const mesh=new T.Mesh(geometry,new T.MeshStandardMaterial({vertexColors:true,roughness:.92,side:T.DoubleSide}));
    // 与 C++ 的网格采样一致，角色及建筑贴合渲染地面。
    function sample(p){
        let lon=Math.atan2(p[2],p[0]);if(lon<0)lon+=2*Math.PI;
        const x=lon/(2*Math.PI)*(w-1),y=Math.acos(Math.max(-1,Math.min(1,p[1])))/Math.PI*(h-1);
        const ix=Math.min(w-2,Math.floor(x)),iy=Math.min(h-2,Math.floor(y)),u=x-ix,v=y-iy,k=iy*w+ix;
        return {height:T.MathUtils.lerp(T.MathUtils.lerp(heights[k],heights[k+1],u),T.MathUtils.lerp(heights[k+w],heights[k+w+1],u),v),
            surface:surfaces[(iy+Number(v>=.5))*w+ix+Number(u>=.5)]};
    }
    return {mesh,sample};
}
