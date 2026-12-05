"""离线处理 Quaternius UAL 动作与 KayKit Rig_Medium 重定向；仅生成动画轨道。
依赖 Python 标准库，不拷贝源蒙皮、比例或水平根运动。
"""
import bisect
import copy
import math
import struct
from merge_animations import unpack_glb, pack_glb

IDENTITY = (0., 0., 0., 1.)
ZERO = (0., 0., 0.)
BONE_MAP = {
    "pelvis": "hips", "spine_01": "spine", "spine_03": "chest", "Head": "head",
    **{target + "_" + side: source + "." + side
       for side in ("l", "r")
       for target, source in (("upperarm", "upperarm"), ("lowerarm", "lowerarm"),
                              ("hand", "hand"), ("thigh", "upperleg"),
                              ("calf", "lowerleg"), ("foot", "foot"), ("ball", "toes"))},
}


def norm(q):
    size = math.sqrt(sum(x*x for x in q))
    if not math.isfinite(size) or size < 1e-8:
        raise ValueError("非法动画四元数")
    return tuple(x / size for x in q)


def mul(a, b):
    x, y, z, w = a
    u, v, t, s = b
    return (w*u+x*s+y*t-z*v, w*v-x*t+y*s+z*u,
            w*t+x*v-y*u+z*s, w*s-x*u-y*v-z*t)


def inv(q):
    return (-q[0], -q[1], -q[2], q[3])


def rotate(q, v):
    return mul(mul(q, (*v, 0.)), inv(q))[:3]


def add(a, b):
    return tuple(x+y for x, y in zip(a, b))


def accessor(doc, data, index, width):
    a = doc["accessors"][index]
    if (a["componentType"] != 5126 or a["type"] != {1:"SCALAR", 3:"VEC3", 4:"VEC4"}[width]
            or "sparse" in a or "extensions" in a):
        raise ValueError("重定向只支持未压缩浮点动画访问器")
    view = doc["bufferViews"][a["bufferView"]]
    if view.get("buffer", 0) != 0 or "extensions" in view:
        raise ValueError("动画缓冲非法")
    start = view.get("byteOffset", 0) + a.get("byteOffset", 0)
    stride = view.get("byteStride", width*4)
    end = start + (a["count"]-1)*stride + width*4
    if a["count"] < 1 or start < view.get("byteOffset",0) or end > view.get("byteOffset",0)+view["byteLength"] or end > len(data):
        raise ValueError("动画访问器越界")
    rows = [struct.unpack_from("<"+"f"*width, data, start+i*stride) for i in range(a["count"])]
    if any(not math.isfinite(v) for row in rows for v in row):
        raise ValueError("动画访问器含非有限值")
    return rows


def emit(doc, data, rows, width):
    data.extend(b"\0" * (-len(data) % 4))
    offset = len(data)
    for row in rows:
        data.extend(struct.pack("<"+"f"*width, *row))
    view = len(doc["bufferViews"])
    doc["bufferViews"].append({"buffer":0,"byteOffset":offset,"byteLength":len(data)-offset})
    result = len(doc["accessors"])
    a = {"bufferView":view,"componentType":5126,"count":len(rows),"type":{1:"SCALAR",3:"VEC3",4:"VEC4"}[width]}
    if width == 1:
        a.update(min=[min(r[0] for r in rows)], max=[max(r[0] for r in rows)])
    doc["accessors"].append(a)
    return result


class Rig:
    def __init__(self, doc):
        self.nodes = doc["nodes"]
        self.names = {n["name"]:i for i,n in enumerate(self.nodes) if n.get("name")}
        self.parents = {child:i for i,n in enumerate(self.nodes) for child in n.get("children",[])}
        root = self.names["root"]
        self.order = []
        def visit(i):
            if i in self.order:
                raise ValueError("骨骼层级异常")
            self.order.append(i)
            for child in self.nodes[i].get("children",[]):
                visit(child)
        visit(root)
        self.rotations, self.positions = {}, {}
        for i in self.order:
            n = self.nodes[i]
            if "matrix" in n or max(abs(x-1.) for x in n.get("scale",[1,1,1])) > .002:
                raise ValueError("不支持非单位骨骼缩放或矩阵")
            self.rotations[i] = norm(n.get("rotation",IDENTITY))
            self.positions[i] = tuple(n.get("translation",ZERO))
        # 根节点包含两套资源的轴向转换。
        self.rest_rot, self.rest_pos = self.world(self.rotations, self.positions)

    def world(self, rotations, positions):
        rots, pos = {}, {}
        for i in self.order:
            parent = self.parents.get(i)
            pr = rots.get(parent,IDENTITY)
            rots[i] = norm(mul(pr,rotations[i]))
            pos[i] = add(pos.get(parent,ZERO),rotate(pr,positions[i]))
        return rots,pos


def sample(track, time, rotation=False):
    times, values, interpolation = track
    i = bisect.bisect_right(times,time)-1
    if i < 0:
        return values[0]
    if i >= len(times)-1 or interpolation == "STEP":
        return values[i]
    a,b = values[i],values[i+1]
    t = (time-times[i])/(times[i+1]-times[i])
    if rotation:
        a,b = norm(a),norm(b)
        dot = sum(x*y for x,y in zip(a,b))
        if dot < 0:
            b=tuple(-x for x in b)
            dot=-dot
        if dot < .9995:
            angle=math.acos(min(1.,dot))
            u,v=math.sin((1-t)*angle)/math.sin(angle),math.sin(t*angle)/math.sin(angle)
            return norm(tuple(u*x+v*y for x,y in zip(a,b)))
        return norm(tuple((1-t)*x+t*y for x,y in zip(a,b)))
    return tuple((1-t)*x+t*y for x,y in zip(a,b))


def with_axe_chop(donor):
    """从 UAL 砍树片段派生战斧下劈，只重做右腕旋转，手指和斧柄随腕一起运动。"""
    doc, data = unpack_glb(donor)
    source = next((a for a in doc["animations"] if a["name"] == "TreeChopping_Loop"), None)
    if source is None:
        raise ValueError("战斧下劈缺少 TreeChopping_Loop")
    clip = copy.deepcopy(source)
    clip["name"] = "Axe_Chop"
    for channel in clip["channels"]:
        target = channel["target"]
        if target["path"] != "rotation" or doc["nodes"][target["node"]]["name"] != "hand_r":
            continue
        sampler = clip["samplers"][channel["sampler"]]
        times = accessor(doc, data, sampler["input"], 1)
        rotations = accessor(doc, data, sampler["output"], 4)
        if sampler.get("interpolation", "LINEAR") != "LINEAR" or len(times) != len(rotations):
            raise ValueError("战斧下劈需要逐帧的线性右腕旋转轨道")
        # UAL 右手骨局部轴。起手沿用原姿势，在接触段压腕到底，随后平滑收回。
        axis_length = math.hypot(-.83, .52, .21)
        axis = tuple(v / axis_length for v in (-.83, .52, .21))
        frames = []
        for (time,), rotation in zip(times, rotations):
            phase = time / times[-1][0]
            down = min(1., max(0., (phase - .06) / .27))
            back = min(1., max(0., (phase - .39) / .37))
            weight = down*down*(3-2*down) * (1-back*back*(3-2*back))
            half = math.radians(92) * weight / 2
            delta = tuple(x*math.sin(half) for x in axis) + (math.cos(half),)
            frames.append(norm(mul(rotation, delta)))
        # 独立采样器保留原片段和其他骨骼的轨道。
        channel["sampler"] = len(clip["samplers"])
        clip["samplers"].append(dict(sampler, output=emit(doc, data, frames, 4)))
        doc["animations"].append(clip)
        return pack_glb(doc, data)
    raise ValueError("战斧下劈缺少 hand_r 旋转轨道")


def retarget_kaykit(base, donor, wanted):
    dst, binary = unpack_glb(base)
    src, source_data = unpack_glb(donor)
    source, target = Rig(src), Rig(dst)
    if len(source.order)!=23 or len(target.order)!=65:
        raise ValueError("KayKit/UAL 骨架不是已校验的 23/65 节点版本")
    mapping = {target.names[t]:source.names[s] for t,s in BONE_MAP.items()}
    if any(t not in target.order or s not in source.order for t,s in mapping.items()):
        raise ValueError("重定向映射超出骨架")
    hips, pelvis = source.names["hips"],target.names["pelvis"]
    if source.rest_pos[hips][1]<=0 or target.rest_pos[pelvis][1]<=0:
        raise ValueError("重定向资源不是已校验的 Y-up 坐标")
    ratio = target.rest_pos[pelvis][1]/source.rest_pos[hips][1]
    if not .2 < ratio < 5:
        raise ValueError("骨架比例非法")
    if (source.rest_pos[source.names["upperleg.l"]][0] <= source.rest_pos[source.names["upperleg.r"]][0] or
        target.rest_pos[target.names["thigh_l"]][0] <= target.rest_pos[target.names["thigh_r"]][0]):
        raise ValueError("骨架左右轴向不匹配")
    clips = {a["name"]:a for a in src["animations"]}
    output=dst.setdefault("animations",[])
    for name in wanted:
        if name not in clips:
            raise ValueError("缺少 KayKit 动作："+name)
        tracks, times = {}, set()
        for ch in clips[name]["channels"]:
            i,p = ch["target"]["node"],ch["target"]["path"]
            if i not in source.order or p not in ("rotation","translation"):
                continue
            sampler=clips[name]["samplers"][ch["sampler"]]
            interpolation=sampler.get("interpolation","LINEAR")
            if interpolation not in ("LINEAR","STEP"):
                raise ValueError("不支持的动画插值")
            ts=[x[0] for x in accessor(src,source_data,sampler["input"],1)]
            vs=accessor(src,source_data,sampler["output"],4 if p=="rotation" else 3)
            if len(ts)!=len(vs) or any(b<=a for a,b in zip(ts,ts[1:])):
                raise ValueError("非法动画时间")
            tracks[i,p]=(ts,vs,interpolation)
            times.update(ts)
        if not times or (hips,"translation") not in tracks or any((i,"rotation") not in tracks for i in mapping.values()):
            raise ValueError("动作骨骼轨道不完整")
        times=sorted(times)
        if times[0]<0 or times[-1]<=times[0]:
            raise ValueError("动画时长非法")
        frames={i:[] for i in target.order}
        translations=[]
        for time in times:
            sr=dict(source.rotations)
            sp=dict(source.positions)
            for (i,p),track in tracks.items():
                if p=="rotation":
                    sr[i]=norm(sample(track,time,True))
                else:
                    sp[i]=sample(track,time)
            # 源水平根运动与骨盆水平位移均不驱动目标位置。
            src_world,_=source.world(sr,sp)
            target_world={}
            for i in target.order:
                parent=target_world.get(target.parents.get(i),IDENTITY)
                if i in mapping:
                    s=mapping[i]
                    # 世界空间相对绑定姿态旋转增量，转换回目标父骨骼局部坐标。
                    desired=norm(mul(mul(src_world[s],inv(source.rest_rot[s])),target.rest_rot[i]))
                    local=norm(mul(inv(parent),desired))
                else:
                    local=target.rotations[i]
                if frames[i] and sum(x*y for x,y in zip(frames[i][-1],local))<0:
                    local=tuple(-x for x in local)
                frames[i].append(local)
                target_world[i]=norm(mul(parent,local))
            # 只保留按身高比例缩放的骨盆竖直起伏；实际水平位移由 Motion Provider 执行。
            offset=(sp[hips][1]-source.positions[hips][1])*ratio
            offset=max(-.35,min(.35,offset))
            parent=target.rest_rot[target.parents[pelvis]]
            translations.append(add(target.positions[pelvis],rotate(inv(parent),(0.,offset,0.))))
        time_accessor=emit(dst,binary,[(t-times[0],) for t in times],1)
        animation={"name":name,"channels":[],"samplers":[]}
        def channel(i,path,rows,width):
            n=len(animation["samplers"])
            animation["samplers"].append({"input":time_accessor,"output":emit(dst,binary,rows,width),"interpolation":"LINEAR"})
            animation["channels"].append({"sampler":n,"target":{"node":i,"path":path}})
        for i in target.order:
            channel(i,"rotation",frames[i],4)
            channel(i,"translation",translations if i==pelvis else [target.positions[i]]*len(times),3)
        output[:]=[a for a in output if a.get("name")!=name]
        output.append(animation)
    return pack_glb(dst,binary)
