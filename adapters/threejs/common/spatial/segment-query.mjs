import {Line3,Vector3} from '../../vendor/three.module.js';
// 使用 Three.js 几何查询；不依赖渲染节点或重复维护物理状态。
export function createSegmentQuery(){
    const from=new Vector3(),to=new Vector3(),center=new Vector3(),closest=new Vector3();
    const line=new Line3(from,to),epsilon=1e-10;
    return (segment,spheres,count,radius,margin,escape)=>{
        from.fromArray(segment,0);to.fromArray(segment,3);
        const zero=from.equals(to);
        for(let i=0;i<count;i++){
            const o=i*4;center.fromArray(spheres,o);
            const r=radius>0?2*radius*Math.sin((spheres[o+3]+margin)/(2*radius)):spheres[o+3]+margin;
            const start2=from.distanceToSquared(center),end2=to.distanceToSquared(center);
            const near2=zero?start2:line.closestPointToPoint(center,true,closest).distanceToSquared(center);
            if(escape&&start2<r*r&&end2>start2+epsilon&&near2>=start2-epsilon)continue;
            if(near2<r*r-epsilon)return 1;
        }
        return 0;
    };
}
