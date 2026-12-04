const assert=require('node:assert/strict'),path=require('node:path'),fs=require('node:fs');
const NautilusClient=require('./nautilus-client.js');
const checkLayout=require('./ui/layout-smoke.cjs');
const {chromium}=require(path.resolve(process.argv[2],'node_modules/playwright'));
(async()=>{
    const browser=await chromium.launch({args:['--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
    try{
        const page=await browser.newPage({viewport:{width:1024,height:680}});
        const errors=[];page.on('pageerror',e=>{errors.push(e.message);console.error('page error:',e.message);});
        page.on('console',msg=>{if(msg.type()==='warning'||msg.type()==='error')console.log('browser:',msg.text());if(msg.type()==='error'&&/WebGLProgram|Shader Error/.test(msg.text()))errors.push(msg.text());});
        // 使用浏览器真实 Pointer Lock；不再覆盖 requestPointerLock。
        await page.addInitScript(()=>{
            // 在新页面启动前改测试站位，避免旧页面 pagehide 自动保存覆盖它。
            if(sessionStorage.getItem('test-restore-universe')){
                localStorage.setItem('nautilus.world',sessionStorage.getItem('test-restore-universe'));
                sessionStorage.removeItem('test-restore-universe');
            }
        });
        await page.goto(process.argv[3]||'http://127.0.0.1:8080/nautilus/');
        await page.locator('#planet-seed').fill('42');
        await page.locator('[data-style="1"]').click();
        await page.waitForFunction(()=>document.querySelector('#hud').dataset.ready==='true');
        // 游戏开始时模型已完成加载，直接断言并报告真实失败项，不等待无意义的超时。
        assert.equal(await page.locator('#hud').getAttribute('data-art-count'),'19');
        assert.equal(await page.locator('#hud').getAttribute('data-art-total'),'19');
        assert.equal(await page.locator('#portrait').getAttribute('data-rendered'),'true');
        assert.equal(await page.locator('#inventory-panel').isVisible(),false);
        assert.equal(await page.locator('[data-stat="health"]').textContent(),'30/30');
        assert.equal(await page.locator('[data-stat="attack"]').textContent(),'8');
        // 设置 UI 修改真实快捷键，旧键失效、新键生效，恢复后继续原有回归。
        await page.locator('#input-settings-button').click();
        await page.locator('#input-settings [data-action="inventory"][data-slot="0"]').click();
        await page.keyboard.press('j');
        await page.getByRole('button',{name:'保存应用'}).click();
        assert.equal(await page.evaluate(()=>JSON.parse(localStorage.getItem('nautilus.input')).inventory[0]),'KeyJ');
        await page.keyboard.press('b');
        assert.equal(await page.locator('#inventory-panel').isVisible(),false);
        await page.keyboard.press('j');
        await page.waitForFunction(()=>!document.querySelector('#inventory-panel').hidden);
        await page.keyboard.press('j');
        await page.locator('#input-settings-button').click();
        await page.getByRole('button',{name:'恢复默认',exact:true}).click();
        await page.getByRole('button',{name:'保存应用'}).click();
        await checkLayout(page);
        await page.evaluate(async()=>{
            const {PerspectiveCamera,Scene}=await import('../vendor/three.module.js');
            const updateScene=Scene.prototype.updateMatrixWorld;
            Scene.prototype.updateMatrixWorld=function(force){if(this.getObjectByName('universe-planets'))window.testScene=this;return updateScene.call(this,force);};
            const update=PerspectiveCamera.prototype.updateMatrixWorld;
            PerspectiveCamera.prototype.updateMatrixWorld=function(force){if(this.name==='nautilus-world-camera')window.testCamera=this;return update.call(this,force);};
        });
        await page.waitForFunction(()=>!!window.testCamera&&!!window.testScene);
        // 真实角色模型的骨骼挂点与原地转向；不以包围盒中心代替业务位置。
        const rigState=()=>page.evaluate(()=>{
            const actor=testScene.getObjectByName('player-actor');
            if(!actor)return null;
            actor.updateWorldMatrix(true,true);
            const model=actor.children[0],tool=actor.getObjectByName('main-hand-tool');
            const bones=[],props=[];
            actor.traverse(node=>{if(node.isBone)bones.push(node);if(node.isMesh&&/knife|crossbow|throwable/i.test(node.name))props.push(node.name);});
            const root=bones.find(node=>node.name.toLowerCase().replace(/[^a-z0-9]/g,'')==='root');
            const pivot=root&&model.worldToLocal(root.getWorldPosition(actor.position.clone()));
            const grip=tool&&tool.getWorldPosition(actor.position.clone());
            const socket=tool&&tool.parent.getWorldPosition(actor.position.clone());
            let count=0;actor.traverse(n=>{if(n.name==='main-hand-tool')count++;});
            return {position:actor.position.toArray(),rotation:actor.quaternion.toArray(),pivot:pivot?.toArray(),props,
                gripDistance:grip&&grip.distanceTo(socket),hand:tool?.parent.name,count};
        });
        const assertRig=state=>{
            assert.ok(state?.pivot,'实际 GLB 根骨骼必须存在');
            assert.ok(Math.hypot(state.pivot[0],state.pivot[2])<1e-4,'水平根位移必须消除');
            assert.equal(state.hand.toLowerCase().replace(/[^a-z0-9]/g,''),'handr');
            assert.equal(state.count,1);assert.deepEqual(state.props,[]);
            assert.ok(Math.abs(state.gripDistance-.065)<1e-4,'斧柄位于手腕向掌心 6.5 厘米处');
        };
        // 记录真实提交到 WASM 的离散动作；首次点击不得顺带使用道具。
        await page.evaluate(()=>{
            window.testPrimaryActions=[];window.testFreezeSimulation=false;window.testSecondary=false;window.testGuardSeen=false;window.testStance='';window.testSwing=0;
            const snapshot=NautilusClient.prototype.snapshot;
            NautilusClient.prototype.snapshot=function(){const s=snapshot.call(this);testStance=s.stance;testSwing=s.swing;return s;};
            // 人物预览用例只隔离模拟步，不替换真实渲染、输入或 Pointer Lock。
            const advance=NautilusClient.prototype.update;
            NautilusClient.prototype.update=function(ms){return window.testFreezeSimulation?0:advance.call(this,ms);};
            const input=NautilusClient.prototype.input;
            NautilusClient.prototype.input=function(walk,steer,flags,action=0){
                if(action===3)testPrimaryActions.push(action);
                testSecondary=!!(flags&4);if(testSecondary)testGuardSeen=true;
                return input.call(this,walk,steer,flags,action);
            };
        });
        await page.mouse.click(430,300);
        await page.waitForFunction(()=>document.pointerLockElement===document.querySelector('#world-canvas')&&document.body.classList.contains('mouse-locked'));
        assert.deepEqual(await page.evaluate(()=>testPrimaryActions),[]);
        assert.equal(await page.locator('#hud').getAttribute('data-mouse-status'),'鼠标锁定 · Esc 释放');
        const rigBefore=await rigState();assertRig(rigBefore);
        for(const key of ['a','d']){
            await page.keyboard.down(key);await page.waitForTimeout(450);await page.keyboard.up(key);
            const after=await rigState();assertRig(after);
            assert.ok(Math.hypot(...after.position.map((v,i)=>v-rigBefore.position[i]))<1e-6,'原地转向不得改变根位置');
        }
        // 实体不会因相机遮挡或角色接近而被隐藏。
        const visibleObstacles=()=>page.evaluate(()=>{
            const groups=testScene.getObjectByName('surface-details').children.filter(g=>g.userData.obstacleKind||g.userData.resourceKind);
            return {count:groups.length,hidden:groups.filter(g=>!g.visible).length};
        });
        const initialObstacles=await visibleObstacles();assert.ok(initialObstacles.count>100);assert.equal(initialObstacles.hidden,0);
        const positions=await page.evaluate(()=>testScene.getObjectByName('universe-planets').children.filter(x=>x.isMesh).map(x=>[x.userData.planetId,...x.position.toArray()]));
        assert.ok(positions.length>100);
        assert.equal(new Set(positions.map(x=>x[0])).size,positions.length);
        await page.waitForFunction(()=>{
            const {points,spheres,visible}=document.querySelector('#hud').dataset;
            return Number(visible)>0&&Number(points)+Number(spheres)>=Number(visible);
        });
        const before=await page.evaluate(()=>window.testCamera.position.toArray());
        // 锁定后不按任何鼠标键即可环视；使用确定的相对移动量验证镜头响应。
        await page.evaluate(()=>window.dispatchEvent(new MouseEvent('mousemove',{movementX:220,movementY:100})));
        await page.waitForFunction(([x,y])=>Math.abs(testCamera.position.x-x)>2&&testCamera.position.y>y+1,before);
        assert.deepEqual(await page.evaluate(()=>testPrimaryActions),[]);
        assert.deepEqual(await visibleObstacles(),initialObstacles);
        await page.mouse.down({button:'right'});
        await page.waitForFunction(()=>testSecondary&&testGuardSeen&&testStance==='guard');
        assert.deepEqual(await page.evaluate(()=>testPrimaryActions),[]);
        // 双键冲突：实际左键指令到达 C++，防御期间不得挥动或采集。
        await page.mouse.down({button:'left'});await page.mouse.up({button:'left'});
        await page.waitForFunction(()=>testPrimaryActions.length===1);
        await page.waitForTimeout(100);
        assert.equal(await page.evaluate(()=>testSwing),0);
        assert.deepEqual(await page.evaluate(()=>testPrimaryActions),[3]);
        await page.mouse.up({button:'right'});
        await page.waitForFunction(()=>!testSecondary&&testStance==='walk');
        // 再按住右键，以 Esc 退出而不是先释放，验证不会留下防御状态。
        await page.mouse.down({button:'right'});
        await page.waitForFunction(()=>testStance==='guard');
        // Esc 退出后，鼠标移动不再影响相机，界面可重新点击。
        await page.keyboard.press('Escape');
        await page.waitForFunction(()=>document.pointerLockElement===null&&!document.body.classList.contains('mouse-locked'));
        await page.mouse.up({button:'right'});
        await page.waitForFunction(()=>!testSecondary&&testStance==='walk');
        // 等待解锁与姿态更新完成后的实际渲染帧，避免拿上一帧的位置做断言。
        await page.evaluate(()=>new Promise(resolve=>requestAnimationFrame(()=>requestAnimationFrame(()=>requestAnimationFrame(resolve)))));
        const released=await page.evaluate(()=>testCamera.position.toArray());
        await page.evaluate(()=>window.dispatchEvent(new MouseEvent('mousemove',{movementX:200,movementY:100})));
        await page.waitForTimeout(100);
        const still=await page.evaluate(()=>testCamera.position.toArray());
        assert.ok(Math.hypot(...still.map((v,i)=>v-released[i]))<.05,'解锁后鼠标不能驱动镜头');
        assert.equal(await page.locator('#hud').getAttribute('data-mouse-status'),'点击画面锁定鼠标');
        // 共享光标确实被网页加载；校验 SVG 解码尺寸而非只检查文件名。
        const cursorStates=await page.evaluate(async()=>{
            const images=[];
            for(const name of ['arrow','point','grab','grabbing']){
                const image=new Image();image.src='ui/cursors/'+name+'.svg';await image.decode();
                images.push([image.naturalWidth,image.naturalHeight]);
            }
            return {images,world:getComputedStyle(document.querySelector('#world-canvas')).cursor};
        });
        assert.deepEqual(cursorStates.images,[[32,32],[32,32],[32,32],[32,32]]);
        assert.ok(cursorStates.world.includes('arrow.svg'));
        // B 在鼠标锁定时打开背包，并释放光标；关闭背包不重新锁定。
        await page.mouse.click(430,300);
        await page.waitForFunction(()=>document.pointerLockElement===document.querySelector('#world-canvas')&&document.body.classList.contains('mouse-locked'));
        assert.equal(await page.locator('#world-canvas').evaluate(e=>getComputedStyle(e).cursor),'none');
        await page.keyboard.press('b');
        await page.waitForFunction(()=>!document.pointerLockElement&&!document.querySelector('#inventory-panel').hidden);
        assert.equal(await page.locator('#equipment-preview').getAttribute('data-rendered'),'true');
        // 人物预览真实鼠标拖动：只改变预览像素和角度，不改变头像或世界镜头。
        const figure=page.locator('#equipment-preview'),rect=await figure.boundingBox();
        assert.ok((await figure.evaluate(e=>getComputedStyle(e).cursor)).includes('grab.svg'));
        assert.ok((await page.locator('#bag-tabs [data-bag="0"]').evaluate(e=>getComputedStyle(e).cursor)).includes('point.svg'));
        await page.evaluate(()=>{testFreezeSimulation=true;});
        // 相机继续真实渲染；隔离背包期间可能发生的自动战斗/重生位移。
        await page.evaluate(()=>new Promise(resolve=>requestAnimationFrame(()=>requestAnimationFrame(resolve))));
        const viewBefore=await page.evaluate(()=>({figure:document.querySelector('#equipment-preview').toDataURL(),portrait:document.querySelector('#portrait').toDataURL(),camera:testCamera.position.toArray(),yaw:Number(document.querySelector('#equipment-preview').dataset.previewYaw)}));
        await page.mouse.move(rect.x+rect.width*.3,rect.y+rect.height*.5);
        await page.mouse.down();
        assert.ok((await figure.evaluate(e=>getComputedStyle(e).cursor)).includes("grabbing.svg"));
        await page.mouse.move(rect.x+rect.width*.7,rect.y+rect.height*.5,{steps:5});
        await page.mouse.up();
        await page.waitForFunction(y=>Math.abs(Number(document.querySelector('#equipment-preview').dataset.previewYaw)-y)>.1,viewBefore.yaw);
        const viewAfter=await page.evaluate(()=>({figure:document.querySelector('#equipment-preview').toDataURL(),portrait:document.querySelector('#portrait').toDataURL(),camera:testCamera.position.toArray(),yaw:Number(document.querySelector('#equipment-preview').dataset.previewYaw)}));
        assert.notEqual(viewBefore.figure,viewAfter.figure);
        assert.equal(viewBefore.portrait,viewAfter.portrait);
        assert.ok(Math.hypot(...viewAfter.camera.map((v,i)=>v-viewBefore.camera[i]))<.1,`预览拖动不得改变世界相机：${JSON.stringify({before:viewBefore.camera,after:viewAfter.camera})}`);
        await page.evaluate(()=>{testFreezeSimulation=false;});
        await page.mouse.move(rect.x+rect.width*.4,rect.y+rect.height*.5);
        assert.equal(Number(await figure.getAttribute('data-preview-yaw')),viewAfter.yaw);
        assert.equal(await page.evaluate(()=>document.pointerLockElement),null);
        assert.equal(await page.locator('[data-position="main_hand"]').getAttribute('data-definition-id'),'nautilus_sword');
        assert.equal(await page.locator('.equipment-slot.equipped').count(),7);
        // 所有真实物品必须有可见 SVG，空背包格子不绘制图标。
        const visibleIcons=await page.locator('.equipment-slot.equipped, #item-grid [data-definition-id]').evaluateAll(nodes=>
            Promise.all(nodes.map(async node=>{
                const symbol=node.querySelector('.ui-icon');
                if(symbol instanceof HTMLImageElement){
                    // 目录图标与 Godot 共用独立 SVG 文件，等待浏览器真正解码后校验尺寸。
                    await symbol.decode();
                    return {icon:symbol.dataset.icon,width:symbol.naturalWidth,height:symbol.naturalHeight};
                }
                const bounds=symbol?.getBBox();
                return {icon:symbol?.dataset.icon,width:bounds?.width||0,height:bounds?.height||0};
            })));
        assert.equal(visibleIcons.length,19);
        assert.ok(visibleIcons.every(x=>x.icon&&x.icon!=='resource'&&x.width>0&&x.height>0),'every supported item has its own nonempty icon');
        // 真正鼠标拖放：不允许错槽、点击不换装、拖回背包后恢复槽位轮廓。
        await page.locator('[data-position="head"]').dragTo(page.locator('#item-grid .item-cell.empty').first());
        await page.waitForFunction(()=>!document.querySelector('[data-position="head"]').dataset.definitionId);
        assert.equal(await page.locator('[data-position="head"] svg').getAttribute('data-icon'),'slot_head');
        await page.locator('#bag-tabs [data-bag="0"]').click();
        const helmet=page.locator('#item-grid [data-definition-id="nautilus_helmet"]');
        await helmet.click();
        assert.equal(await page.locator('[data-position="head"] svg').getAttribute('data-icon'),'slot_head');
        await helmet.dragTo(page.locator('[data-position="main_hand"]'));
        assert.equal(await page.locator('[data-position="main_hand"]').getAttribute('data-definition-id'),'nautilus_sword');
        await helmet.dragTo(page.locator('[data-position="head"]'));
        await page.waitForFunction(()=>document.querySelector('[data-position="head"]').dataset.definitionId==='nautilus_helmet');
        assert.equal(await page.locator('[data-position="head"] svg').getAttribute('data-icon'),'gear_helmet');
        assert.equal(Number(await figure.getAttribute('data-preview-yaw')),viewAfter.yaw,'换装保持预览角度');
        // 移动材料到第三包，再精确放到指定格号；返回首包继续原回归。
        await page.locator('#item-grid [data-definition-id="nautilus_wood"]').dragTo(page.locator('#bag-tabs [data-bag="2"]'));
        await page.locator('#bag-tabs [data-bag="2"]').click();
        const wood=page.locator('#item-grid [data-definition-id="nautilus_wood"]');
        await wood.dragTo(page.locator('#item-grid [data-cell="4"]'));
        assert.equal(await wood.getAttribute('data-cell'),'4');
        page.once('dialog',dialog=>dialog.accept('材料'));
        await page.locator('.bag-rename').click();
        await page.waitForFunction(()=>document.querySelector('[data-bag="2"]').textContent==='材料');
        await wood.dragTo(page.locator('#bag-tabs [data-bag="0"]'));
        await page.locator('#bag-tabs [data-bag="0"]').click();
        assert.equal(await page.locator('#item-grid [data-definition-id="nautilus_tool"]').count(),1);
        await page.keyboard.press('b');
        assert.equal(await page.locator('#inventory-panel').isVisible(),false);
        assert.equal(await page.evaluate(()=>document.pointerLockElement),null);
        await page.mouse.move(650,300);await page.mouse.wheel(0,-1500);
        await page.waitForFunction(()=>testCamera.position.distanceTo(testScene.getObjectByName('player-actor').position)<5);
        // 连续缩放：滚轮进入中景，再由同一相机到完整宇宙。
        await page.mouse.wheel(0,3800);
        await page.waitForFunction(()=>Number(document.querySelector('#hud').dataset.distance)>45);
        await page.keyboard.press('v');
        await page.waitForFunction(()=>{
            const d=document.querySelector('#hud').dataset;
            return Number(d.space)>.99&&Number(d.surface)===0&&Number(d.visible)===Number(d.total);
        });
        assert.deepEqual(await page.evaluate(()=>testScene.getObjectByName('universe-planets').children.filter(x=>x.isMesh).map(x=>[x.userData.planetId,...x.position.toArray()])),positions);
        assert.equal(await page.evaluate(()=>testScene.getObjectByName('surface-details').visible),false);
        assert.equal(await page.locator('.hud-footer').count(),0);
        assert.equal(await page.locator('#home-panel').isVisible(),false);
        assert.equal(await page.locator('#shop').isVisible(),false);
        // 用实际场景投影位置点击远景星球，而不是直接调用旅行接口。
        const pick=await page.evaluate(()=>{
            const c=document.querySelector('#world-canvas'),r=c.getBoundingClientRect();
            const rows=testScene.getObjectByName('universe-planets').children.filter(o=>o.isSprite&&o.visible).map(o=>{
                const p=o.position.clone().project(testCamera);return {id:o.userData.planetId,x:r.left+(p.x+1)*r.width/2,y:r.top+(1-p.y)*r.height/2};
            });
            return rows.find(p=>p.x>300&&p.x<r.width-70&&p.y>200&&p.y<r.height-60&&document.elementFromPoint(p.x,p.y)===c&&rows.every(q=>q===p||Math.hypot(q.x-p.x,q.y-p.y)>3));
        });
        assert.ok(pick,'宇宙中至少有一个可点击的光点');
        await page.mouse.click(pick.x,pick.y);
        await page.waitForFunction(id=>!document.querySelector('#universe-menu').hidden&&document.querySelector('#star-list button.selected')?.dataset.planetId===id,pick.id);
        await page.click('#star-close');
        await page.keyboard.press('Home');
        await page.waitForFunction(()=>Number(document.querySelector('#hud').dataset.distance)<12&&Number(document.querySelector('#hud').dataset.surface)===1);
        assert.equal(await page.evaluate(()=>testScene.getObjectByName('surface-details').visible),true);
        await page.mouse.click(500,300);
        await page.waitForFunction(()=>document.pointerLockElement===document.querySelector('#world-canvas'));
        await page.keyboard.press('e');
        await page.waitForFunction(()=>document.querySelector('#message').textContent.includes('采到'));
        await page.keyboard.press('b');
        await page.waitForFunction(()=>document.querySelector('[data-stat="berries"]').textContent==='11');
        assert.equal(await page.locator('#item-grid [data-definition-id="nautilus_berry"] .item-count').textContent(),'×11');
        await page.keyboard.press('t');
        await page.click('#sellBerry');
        await page.waitForFunction(()=>document.querySelector('#shop-info').textContent.includes('金币 23'));
        await page.click('#buySeed');
        await page.waitForFunction(()=>document.querySelector('#shop-info').textContent.includes('金币 21'));
        await page.keyboard.press('t');
        await page.mouse.click(500,300);
        await page.waitForFunction(()=>document.pointerLockElement===document.querySelector('#world-canvas'));
        await page.keyboard.press('r');
        await page.waitForFunction(()=>document.querySelector('#message').textContent.includes('已种下'));
        await page.waitForFunction(()=>localStorage.getItem('nautilus.world')?.includes('merchant_seeds: 29'));
        await page.keyboard.press('t');
        assert.equal(await page.locator('#buyTool').isDisabled(),true);
        await page.waitForFunction(()=>document.querySelector('#shop-info').textContent.includes('金币 21'));
        await page.keyboard.press('b');
        await page.locator('#bag-tabs [data-bag="0"]').click();
        await page.locator('#item-grid [data-definition-id="nautilus_steel_tool"]').dragTo(page.locator('[data-position="main_hand"]'));
        await page.waitForFunction(()=>document.querySelector('[data-stat="attack"]').textContent==='9'&&document.querySelector('[data-position="main_hand"]').dataset.definitionId==='nautilus_steel_tool');
        assert.equal(await page.locator('#item-grid [data-definition-id="nautilus_steel_tool"]').count(),0);
        assert.equal(await page.locator('#item-grid [data-definition-id="nautilus_tool"]').count(),1);
        await page.locator('#item-grid [data-definition-id="nautilus_tool"]').dragTo(page.locator('[data-position="main_hand"]'));
        await page.waitForFunction(()=>document.querySelector('[data-stat="attack"]').textContent==='5');
        await page.locator('#item-grid [data-definition-id="nautilus_steel_tool"]').dragTo(page.locator('[data-position="main_hand"]'));
        await page.waitForFunction(()=>document.querySelector('[data-stat="attack"]').textContent==='9');
        await page.waitForFunction(()=>/equipped:[\s\S]*?definition_id: nautilus_steel_tool\s+slot: 0/.test((localStorage.getItem('nautilus.world')||'').split('bag_names:')[0]));
        await page.keyboard.press('b');
        // 读取真实存档，向出生点后方空地转身，避免时间敏感的自动转向测试。
        // 用真实 C++ 输入转身，测试存档往返，不直接伪造业务数据。
        const site=path.resolve('build/web/site/nautilus'),module=await require(path.join(site,'nautilus.js'))({wasmBinary:fs.readFileSync(path.join(site,'nautilus.wasm'))});
        const client=new NautilusClient(module);
        const load=async()=>client.restoreUniverse(await page.evaluate(()=>localStorage.getItem('nautilus.world')));
        await load();
        const origin=client.planets().find(p=>p.id===client.universe().current_planet_id);
        assert.deepEqual(positions,client.planets().filter(p=>p.id!==origin.id).map(p=>[String(p.id),(p.x-origin.x)*5,(p.y-origin.y)*5,(p.z-origin.z)*5]));
        assert.equal(client.snapshot().bush_count,2);
        client.input(0,1,0,0);
        for(let n=0;n<300&&client.snapshot().player.f[2]<.995;n++)client.update(20);
        client.pause();assert.ok(client.snapshot().player.f[2]>.99);
        await page.evaluate(text=>sessionStorage.setItem('test-restore-universe',text),client.saveUniverse());
        await page.reload();
        await page.waitForFunction(()=>document.querySelector('#hud').dataset.ready==='true');
        await load();assert.equal(client.snapshot().bush_count,2);
        assert.equal(await page.locator('[data-stat="attack"]').textContent(),'9');
        await page.keyboard.press('b');
        assert.equal(await page.locator('[data-stat="gold"]').textContent(),'21');
        assert.equal(await page.locator('[data-position="main_hand"]').getAttribute('data-definition-id'),'nautilus_steel_tool');
        await page.keyboard.press('h');
        await page.click('#gatherWood');
        await page.waitForFunction(()=>document.querySelector('#home-info').textContent.includes('木材 21'));
        await page.click('#gatherStone');
        await page.waitForFunction(()=>document.querySelector('#home-info').textContent.includes('石料 21'));
        await page.selectOption('#building-kind','3');
        await page.click('#craft-kit');
        await page.click('#start-preview');
        await page.waitForSelector('#placement:not([hidden])');
        await page.click('#rotate-ghost');
        await page.click('#cancel-preview');
        assert.equal(await page.locator('#placement').isVisible(),false);
        await page.click('#craftBench');
        await page.waitForFunction(()=>document.querySelector('#home-info').textContent.includes('长椅 3'));
        await page.click('#placeBench');
        await page.waitForFunction(()=>document.querySelector('#home-info').textContent.includes('已摆放 1'));
        await page.waitForFunction(()=>localStorage.getItem('nautilus.world')?.includes('next_building_id: 2'));
        await page.reload();
        await page.waitForFunction(()=>document.querySelector('#hud').dataset.ready==='true');
        await page.keyboard.press('h');
        await page.waitForFunction(()=>document.querySelector('#home-info').textContent.includes('已摆放 1'));
        await page.keyboard.press('h');
        await page.mouse.click(650,300);
        await page.waitForFunction(()=>document.pointerLockElement===document.querySelector('#world-canvas')&&document.body.classList.contains('mouse-locked'));
        await page.keyboard.down('w');
        await page.waitForTimeout(700);await page.keyboard.up('w');
        await page.evaluate(()=>{
            window.testActualSwing=false;
            const snapshot=NautilusClient.prototype.snapshot;
            NautilusClient.prototype.snapshot=function(){
                const s=snapshot.call(this);
                if(s.swing>0)testActualSwing=true;
                return s;
            };
        });
        await page.mouse.down({button:'left'});await page.mouse.up({button:'left'});
        await page.waitForFunction(()=>testActualSwing);
        await page.keyboard.press('Escape');
        await page.waitForFunction(()=>document.pointerLockElement===null&&!document.body.classList.contains('mouse-locked'));
        await page.waitForTimeout(400);await load();
        const home=client.universe().home_planet_id,target=client.planets().find(p=>p.status===0&&p.style===2);
        assert.ok(target);assert.equal(client.snapshot().planet.style,1);assert.equal(client.snapshot().planet.seed,42);
        await page.keyboard.press('m');
        await page.locator('#star-filter').selectOption('0');
        await page.locator('[data-planet-id="'+target.id+'"]').click();
        await page.click('#star-visit');
        await page.waitForFunction(()=>document.querySelector('#hud').dataset.style==='2'&&document.querySelector('#hud').dataset.owned==='false');
        await page.keyboard.press('b');
        assert.equal(await page.locator('[data-stat="gold"]').textContent(),'21');
        await page.keyboard.press('b');
        await page.keyboard.press('m');
        await page.locator('[data-planet-id="'+target.id+'"]').click();
        page.once('dialog',dialog=>dialog.accept());
        await page.click('#star-claim');
        await page.waitForFunction(()=>document.querySelector('#hud').dataset.style==='2'&&document.querySelector('#hud').dataset.owned==='true');
        await load();assert.equal(client.universe().home_planet_id,target.id);
        assert.equal(client.planets().find(p=>p.id===home).status,2);
        await page.keyboard.press('m');
        await page.locator('[data-planet-id="'+home+'"]').click();
        await page.click('#star-visit');
        await page.waitForFunction(()=>document.querySelector('#hud').dataset.style==='1'&&document.querySelector('#hud').dataset.owned==='false');
        await page.keyboard.press('h');
        await page.waitForFunction(()=>document.querySelector('#home-info').textContent.includes('已摆放 1'));
        await page.keyboard.press('b');
        client.dispose();
        assert.deepEqual(errors,[]);
        if(process.argv[4])await page.screenshot({path:process.argv[4]});
        console.log('Nautilus C++ browser gameplay passed');
    }finally{await browser.close();}
})().catch(e=>{console.error(e);process.exitCode=1;});
