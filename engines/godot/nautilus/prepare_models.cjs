// 在构建目录中解码压缩网格，保留模型材质、骨架和动画，供 Godot 原生导入。
const fs = require('node:fs/promises');
const path = require('node:path');
const {createRequire} = require('node:module');
const [tools, source, output] = process.argv.slice(2);
const local = createRequire(path.resolve(tools, 'package.json'));

async function main() {
    const {NodeIO} = local('@gltf-transform/core');
    const {ALL_EXTENSIONS} = local('@gltf-transform/extensions');
    const {MeshoptDecoder} = local('meshoptimizer');
    await MeshoptDecoder.ready;
    const io = new NodeIO().registerExtensions(ALL_EXTENSIONS).registerDependencies({
        'meshopt.decoder': MeshoptDecoder,
        'draco3d.decoder': await local('draco3dgltf').createDecoderModule()
    });
    const catalog = JSON.parse(await fs.readFile(path.join(source,'catalog.json'),'utf8'));
    await fs.mkdir(output,{recursive:true});
    // 基础蒙皮与动作包分别转换：不能依赖上次构建遗留的 player.glb。
    for (const model of catalog.models) for (const filename of new Set([model.file, model.source_file].filter(Boolean))) {
        const doc = await io.read(path.join(source,filename));
        // 角色的水平位移由球面模拟驱动；动画只提供竖直起伏与骨骼姿势。
        if (model.rig) for (const animation of doc.getRoot().listAnimations()) {
            for (const channel of animation.listChannels()) {
                if (channel.getTargetPath()!=='translation' || channel.getTargetNode()?.getName()!==model.rig.root_bone) continue;
                const sampler=channel.getSampler(), output=sampler.getOutput();
                const values=output.getArray().slice(), cubic=sampler.getInterpolation()==='CUBICSPLINE';
                const rest=channel.getTargetNode().getTranslation();
                for (let i=0;i<values.length;i+=3) {
                    const tangent=cubic && (i/3)%3!==1;
                    values[i]=tangent?0:rest[0];
                    values[i+2]=tangent?0:rest[2];
                }
                sampler.setOutput(output.clone().setArray(values));
            }
        }
        for (const ext of doc.getRoot().listExtensionsUsed()) {
            if (ext.extensionName === 'KHR_mesh_quantization') {
                // Godot 的 glTF 导入器需要标准浮点顶点。索引和骨骼编号保留整数。
                for (const mesh of doc.getRoot().listMeshes()) for (const prim of mesh.listPrimitives()) {
                    for (const attributes of [prim,...prim.listTargets()]) for (const semantic of attributes.listSemantics()) {
                        const accessor = attributes.getAttribute(semantic);
                        if (semantic.startsWith('JOINTS_') || accessor.getArray() instanceof Float32Array) continue;
                        const width = accessor.getElementSize();
                        const values = new Float32Array(accessor.getCount()*width);
                        const element = [];
                        for (let i=0;i<accessor.getCount();i++) values.set(accessor.getElement(i,element),i*width);
                        accessor.setArray(values).setNormalized(false);
                    }
                }
                ext.dispose();
            }
            if (['EXT_meshopt_compression','KHR_draco_mesh_compression'].includes(ext.extensionName)) ext.dispose();
        }
        await io.write(path.join(output,filename),doc);
    }
    await fs.copyFile(path.join(source,'catalog.json'),path.join(output,'catalog.json'));
    await fs.copyFile(path.join(source,'CREDITS.md'),path.join(output,'CREDITS.md'));
}
main().catch(e=>{console.error(e);process.exitCode=1;});
