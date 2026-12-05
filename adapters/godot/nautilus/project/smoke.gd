extends SceneTree
# 无窗口验证真实 C++ 会话、快照、连续移动、存档以及 Godot 场景初始化。
func _initialize() -> void:
	call_deferred("run")

func check(condition: bool, message: String) -> bool:
	if not condition:
		push_error(message)
		quit(1)
	return condition

func send_key(code:Key,pressed:bool)->void:
	var event:=InputEventKey.new()
	event.physical_keycode=code
	event.pressed=pressed
	Input.parse_input_event(event)
	Input.flush_buffered_events()

func set_search(box:LineEdit,query:String)->void:
	box.text=query
	box.text_changed.emit(query)

func run() -> void:
	var game = NautilusBridge.new()
	if not check(game.start(preload("res://main.gd").data_root(),42,1)==0,"初始化失败"): return
	if not check(game.spatial_smoke(),"Godot 原生空间查询"):return
	if not check(game.motion_smoke(),"Godot 运动执行器：通行、阻挡、跳跃"):return
	var lod:Dictionary=game.lod()
	if not check(lod.has("animation") and lod.counts.size()==3,"LOD 配置桥接"):return
	var budget=preload("res://animation_budget.gd").new()
	budget.configure(lod.animation)
	if not check(budget.classify(2,100,false,false)==3 and budget.classify(3,100,false,true)==0,"离屏动画暂停与关键动作提升"):return
	if not check(budget.classify(0,16,true,false)==0 and budget.classify(1,16,true,false)==1,"动画分级滞回"):return
	var state: Dictionary = game.snapshot()
	if not check(state.actors.size()>=4 and state.attributes.health>0,"角色快照"): return
	var compact:Dictionary=game.frame_snapshot()
	var actor_frame=preload("res://actor_frame.gd").new()
	actor_frame.read(compact)
	if not check(compact.actors.size()==1 and actor_frame.size()==state.actors.size(),"紧凑快照数量"):return
	for i in actor_frame.size():
		if not check(actor_frame.id_at(i)==state.actors[i].id and actor_frame.position_at(i).is_equal_approx(state.actors[i].p) and actor_frame.mode_at(i)==state.actors[i].mode,"紧凑快照与完整快照一致"):return
	var before_revision:int=game.inventory_revision()
	if not check(game.inventory_revision()==before_revision,"只读版本号"):return
	var pool=preload("res://object_pool.gd").new()
	var pooled:Node3D=pool.acquire(func():return Node3D.new())
	pool.recycle(pooled)
	if not check(pool.acquire(func():return Node3D.new())==pooled,"表现对象池复用"):return
	pooled.free()
	# 合批只处理静态表现，验证两实例位置与缩放而非只检查节点存在。
	var batch_parent:=Node3D.new()
	root.add_child(batch_parent)
	var batch_roots:Array[Node3D]=[]
	var shared_mesh:=BoxMesh.new()
	for i in range(2):
		var prop:=Node3D.new()
		var part:=MeshInstance3D.new()
		part.mesh=shared_mesh
		part.position=Vector3(0,1,0)
		prop.add_child(part)
		batch_parent.add_child(prop)
		prop.position=Vector3(1+i*2,0,1)
		batch_roots.append(prop)
	var renderer=preload("res://batch_renderer.gd").new()
	var fallback:Array[Node3D]=renderer.build(batch_parent,batch_roots,{"batch_static":true,"tile_m":96.0})
	if not check(fallback.is_empty() and renderer.batches.size()==1 and renderer.instance_count==2,"静态同网格合批"):return
	renderer.set_scale(2.0)
	var batch:MultiMeshInstance3D=renderer.batches[0].node
	# 无窗口渲染器不保留 GPU 实例数据，检查同一上传函数的输出。
	var transformed:Transform3D=renderer.instance_transform(renderer.batches[0].records[1],batch.position,2.0)
	if DisplayServer.get_name()!="headless":transformed=batch.multimesh.get_instance_transform(1)
	if not check(transformed.origin.is_equal_approx(Vector3(3,2,1)),"批量变换与原地标缩放一致"):return
	batch_parent.queue_free()
	if not check(state.attack.stage==0 and game.read_impacts().is_empty(),"战斗状态与空事件队列"):return
	if not check(game.terrain().heights.size()==129*65 and game.scenery().size()>100,"地形及障碍目录"): return
	if not check(game.inventory().items.size()>0 and game.planets().size()>0,"背包和星球目录"): return
	var before_jump:PackedByteArray=game.save_data()
	if not check(game.submit(0,0,0,4)==0 and game.advance(200)==10,"地面短跳"):return
	var first_height:float=game.snapshot().height
	if not check(game.submit(0,0,8,28)==0 and game.advance(200)==10 and game.snapshot().height>first_height+.6,"空地按下空格触发第二跳"):return
	if not check(game.restore_data(before_jump)==0,"恢复二段跳用例前的位置"):return
	if not check(game.submit(1,0,0,0)==0 and game.advance(100)==5,"模拟固定步"): return
	var after: Dictionary = game.snapshot()
	if not check(after.tick==state.tick+5 and after.actors[0].p.distance_to(state.actors[0].p)>0.001,"真实移动"): return
	if not check(game.submit(0,0,0,18)==0 and game.advance(20)==1,"根运动动作命令"):return
	var dodging:Dictionary=game.snapshot()
	if not check(dodging.stance==4 and dodging.dodge_phase>0 and dodging.dodge_phase<1,"根运动阶段"):return
	game.advance(200)
	game.advance(200)
	after=game.snapshot()
	if not check(after.stance==0 and after.dodge_phase<0,"根运动完成"):return
	var data: PackedByteArray = game.save_data()
	if not check(not data.is_empty(),"生成存档"): return
	game.advance(100)
	if not check(game.restore_data(data)==0 and game.snapshot().universe_tick==after.universe_tick and game.snapshot().actors[0].p.is_equal_approx(after.actors[0].p),"存档恢复"): return
	var scene = load("res://main.tscn").instantiate()
	var temp_save:="user://smoke-%s.yaml"%OS.get_process_id()
	scene.save_path=temp_save
	scene.bindings.path="user://smoke-input-%s.yaml"%OS.get_process_id()
	root.add_child(scene)
	await process_frame
	# 无需实机音频设备的表现配置与事件反馈检查。
	var feedback=scene.view.feedback
	if not check(feedback.config.size()>0 and feedback.impact_sound!=null,"战斗表现配置及合成音效"):return
	if not check(is_equal_approx(feedback.attack_phase({"elapsed_s":.18,"duration_s":.56,"windup_s":.18,"animation":"sword_regular_a"}),feedback.contact_phase("sword_regular_a")),"剑击接触帧映射"):return
	# 检查共享资源尺寸、热点及非空像素；headless 不调用窗口光标接口。
	var cursor_style=preload("res://ui/cursor.gd")
	for row in cursor_style.SHAPES:
		var cursor_texture:Texture2D=cursor_style.texture(row[0])
		if not check(cursor_texture!=null and cursor_texture.get_width()==32 and cursor_texture.get_height()==32,"光标纹理 "+str(row[0])):return
		var cursor_pixels:=Image.new()
		if not check(cursor_pixels.load_svg_from_string(FileAccess.get_file_as_string("res://ui/cursors/"+str(row[0])+".svg"))==OK and cursor_pixels.get_used_rect().get_area()>0,"光标像素非空"):return
		if not check(Rect2(0,0,32,32).has_point(row[2]),"光标热点合法"):return
	if not check(scene.hud.intro.cards[0].mouse_default_cursor_shape==Control.CURSOR_POINTING_HAND,"启动按钮指向光标"):return
	if not check(scene.hud.intro.visible and not scene.hud.intro.continue_button.visible and scene.hud.intro.cards.size()==4,"首次家园选择"):return
	scene.hud.intro.seed_box.value=42
	scene.hud.intro.cards[0].pressed.emit()
	if not check(scene.ready_to_play and scene.view.actors.size()==state.actors.size(),"场景初始化"): return
	var forest_material = scene.view.terrain.material_override
	if not check(forest_material is ShaderMaterial and forest_material.get_shader_parameter("leaves") is Texture2D,"森林落叶纹理"):return
	var fern_meshes := {}
	for child in scene.view.surface.get_children():
		if child is MeshInstance3D and child.material_override is ShaderMaterial and child.material_override.shader == preload("res://fern.gdshader"):
			fern_meshes[child.mesh] = true
	if not check(fern_meshes.size()==4,"森林四种蕨丛实例"):return
	# F8 实际打开面板；仅在测试专用目录验证回写。
	send_key(KEY_F8,true)
	send_key(KEY_F8,false)
	var tuning=scene.tuning
	if not check(tuning.visible and tuning.force_native and scene.allows_world_input(),"F8 配置窗口与游戏可同时使用"):return
	var total_files:int=tuning.files.item_count
	var idx:int=-1
	for i in tuning.files.item_count:
		var tip:String=tuning.files.get_popup().get_item_tooltip(i)
		if not check(not tip.is_empty() and tuning.files.get_item_text(i) not in tip and "写入后" not in tip,"文件悬停只说明用途 "+tuning.files.get_item_text(i)+" "+tip):return
		if tuning.files.get_item_text(i)==tuning.INPUT:idx=i
	if not check(idx>=0,"输入配置目录"):return
	tuning.select_file(idx)
	var lock_field:Dictionary=tuning.documents[tuning.INPUT].rows.back()
	if not check(lock_field.key=="lock_range_m" and "详细" in lock_field.help,"字段名和说明"):return
	var original=scene.view.lock_range_m
	tuning.edit_field("27",lock_field,[])
	set_search(tuning.search,"INPUT_BEHAVIOR.yaml")
	if not check(tuning.files.item_count==1 and tuning.current==tuning.INPUT and tuning.fields.get_child_count()==2,"按文件名搜索显示所有字段"):return
	set_search(tuning.search,"LOCK_RANGE_M")
	if not check(tuning.current==tuning.INPUT and tuning.fields.get_child_count()==1 and tuning.fields.get_child(0).get_child(0).text=="lock_range_m","按字段名搜索"):return
	set_search(tuning.search,"手动锁定目标的最大距离")
	if not check(tuning.current==tuning.INPUT and tuning.fields.get_child_count()==1,"按字段说明搜索"):return
	set_search(tuning.search,"starter_main_hand")
	if not check(tuning.current==tuning.WORLD and tuning.fields.get_child_count()==1,"搜索世界配置末页字段"):return
	await process_frame
	await process_frame
	var field_click:=InputEventMouseButton.new()
	field_click.button_index=MOUSE_BUTTON_RIGHT
	field_click.position=tuning.fields.get_child(0).get_child(0).get_global_rect().get_center()
	field_click.pressed=true
	tuning.push_input(field_click,true)
	field_click.pressed=false
	tuning.push_input(field_click,true)
	await process_frame
	await process_frame
	var focused:Control=tuning.gui_get_focus_owner()
	if not check(tuning.search.text.is_empty() and tuning.files.item_count==total_files and tuning.current==tuning.WORLD and tuning.page>0 and tuning.fields.get_child_count()>1,"右键展开原文件并跳转到字段所在页"):return
	if not check(focused is LineEdit and focused.get_parent().get_child(0).text=="starter_main_hand" and tuning.scroll.get_global_rect().has_point(focused.get_global_rect().get_center()),"跳转字段已定位且可见"):return
	set_search(tuning.search,"无匹配")
	if not check(tuning.files.item_count==0 and tuning.fields.get_child_count()==0 and tuning.reset_button.disabled and tuning.save_button.disabled,"无匹配结果"):return
	set_search(tuning.search,"")
	if not check(tuning.files.item_count==total_files,"清除搜索恢复目录"):return
	tuning.select_file(idx)
	if not check(tuning.documents[tuning.INPUT].rows.back().draft=="27","跨搜索保留文件草稿"):return
	if not check(scene.view.lock_range_m==27,"编辑后自动更新游戏"):return
	var source_root:String=tuning.project_root
	tuning.project_root=ProjectSettings.globalize_path("user://f8-test")
	var target:String=tuning.project_root.path_join(tuning.INPUT)
	DirAccess.make_dir_recursive_absolute(target.get_base_dir())
	var output:=FileAccess.open(target,FileAccess.WRITE)
	output.store_string(tuning.documents[tuning.INPUT].written)
	output.close()
	tuning.write_current()
	if not check(FileAccess.get_file_as_string(target)==tuning.draft(),"独立写入保留注释"):return
	tuning.edit_field("-1",lock_field,[])
	tuning.flush_edits()
	if not check(scene.view.lock_range_m==27,"拒绝非法配置"):return
	tuning.reset_current()
	if not check(scene.view.lock_range_m==original and tuning.documents[tuning.INPUT].written!=tuning.draft(),"重置随包默认值并保留项目写入"):return
	tuning.project_root=source_root
	send_key(KEY_F8,true)
	send_key(KEY_F8,false)
	if not check(not tuning.visible and scene.allows_world_input(),"F8 返回游戏"):return
	if not check(scene.bindings.action_for("Shift")=="sprint" and scene.bindings.action_for("Alt")=="dodge","默认 Shift 快跑、Alt 翻滚"):return
	if not check(scene.bindings.action_for("KeyX")=="" and scene.bindings.action_for("KeyF")=="","无独立重击键"):return
	send_key(KEY_W,true)
	send_key(KEY_W,false)
	send_key(KEY_W,true)
	if not check(scene.pending.is_empty() and not scene.bindings.pressed("sprint"),"双击 W 仍然步行"):return
	send_key(KEY_SHIFT,true)
	if not check(scene.bindings.pressed("sprint") and scene.pending.is_empty(),"按住 Shift 快跑"):return
	send_key(KEY_SHIFT,false)
	if not check(not scene.bindings.pressed("sprint") and scene.bindings.pressed("walk_forward"),"松开 Shift 继续步行"):return
	send_key(KEY_W,false)
	# 可注入时间的输入识别器：不依赖真实等待或 CI 帧率。
	var gesture=preload("res://input_gestures.gd").new()
	if not check(gesture.load_config("res://input_behavior.yaml"),"输入行为配置"):return
	for direction in ["move_left","move_right","walk_back"]:
		if not check(not gesture.direction_pressed(direction,2000),"方向首次点击"):return
		if not check(gesture.direction_pressed(direction,2190),"方向双击闪身"):return
	if not check(not gesture.direction_pressed("move_left",3000) and not gesture.direction_pressed("move_left",3300),"双击超时无闪身"):return
	if not check(gesture.attack_pressed("MouseLeft") and not gesture.attack_pressed("MouseLeft"),"攻击按下只提交一次"):return
	if not check(gesture.attack_released("MouseLeft")==23,"松开仅提交释放意图"):return
	if not check(gesture.attack_pressed("MouseRight",true) and gesture.attack_released("MouseLeft")==0 and gesture.attack_released("MouseRight")==31,"次通道攻击必须由同一按键释放"):return
	gesture.attack_pressed("MouseLeft")
	gesture.cancel_attack()
	if not check(gesture.attack_released("MouseLeft")==0,"闪避取消蓄力输入"):return
	send_key(KEY_ALT,true)
	if not check(scene.pending==[18],"翻滚按下立即提交，无需松开"):return
	send_key(KEY_ALT,false)
	scene.pending.clear()
	scene.gestures.reset()
	for pair in [["move_left","KeyA"],["move_right","KeyD"],["walk_back","KeyS"]]:
		scene.dispatch_action(pair[0],pair[1],false)
		scene.release_key(pair[1])
		scene.dispatch_action(pair[0],pair[1],false)
		if not check(scene.pending==[21] and scene.evade_direction.length()>.9,"双击方向实际提交闪身"):return
		scene.release_key(pair[1])
		scene.pending.clear()
	scene.gestures.reset()
	if not check(scene.game.snapshot().attributes.max_stamina>=300,"测试体力上限"):return
	# 持续按住或系统按键重复不能触发第二跳。
	scene.dispatch_action("jump","Space",false)
	scene.dispatch_action("jump","Space",true)
	if not check(scene.pending==[28] and scene.bindings.pressed("jump"),"只发送一次跳跃按下"):return
	scene.release_key("Space")
	if not check(scene.pending==[28,4] and not scene.bindings.pressed("jump"),"松开空格提交起跳"):return
	scene.release_key("Space")
	if not check(scene.pending==[28,4],"重复释放不产生第二次跳跃"):return
	scene.pending.clear()
	# 用确定性命中事件测试 Godot 消费、局部顿帧和重复事件去重；不伪造 C++ 伤害。
	var live:Dictionary=scene.game.snapshot()
	var target_row:Dictionary=live.actors[1]
	var simulated:Dictionary={"event_id":1,"tick":1,"attacker_id":live.actors[0].id,"target_id":target_row.id,
		"attacker_kind":0,"target_kind":1,"flags":8,"damage":5.0,"gear":3,
		"p":target_row.p,"direction":target_row.f}
	feedback.consume([simulated],scene.view.terrain,live.actors[0].p,live.radius,int(live.actors[0].id))
	if not check(feedback.is_outgoing_frozen(int(live.actors[0].id)) and feedback.reaction(int(target_row.id))>0,"局部顿帧与受击反应"):return
	var effect_count:int=feedback.effect_nodes.size()
	feedback.consume([simulated],scene.view.terrain,live.actors[0].p,live.radius,int(live.actors[0].id))
	if not check(effect_count>0 and feedback.effect_nodes.size()==effect_count,"粒子/音效事件只执行一次"):return
	feedback.advance(1.0)
	if not check(not feedback.is_frozen(int(target_row.id)) and feedback.camera_offset()==Vector2.ZERO,"顿帧和相机震动恢复"):return
	feedback.reset()
	# 检查实际骨骼武器采样与空间扫掠，命中测试不依赖随机野兽站位。
	var sweep=scene.view.weapon_sweep
	if not check(not scene.view.combat_debug.enabled and not sweep.debug_enabled,"调试默认关闭"):return
	var debug_key:=InputEventKey.new()
	debug_key.physical_keycode=KEY_F9
	debug_key.pressed=true
	root.push_input(debug_key,true)
	scene.view.draw_state(scene.game.snapshot())
	if not check(scene.view.combat_debug.enabled and sweep.debug_enabled and scene.view.combat_debug.panel.visible,"开启调试显示"):return
	var capsule:Dictionary=sweep.hurt_capsule({"kind":1,"p":scene.game.snapshot().actors[0].p},scene.view.terrain,feedback.config)
	if not check(is_equal_approx(float(capsule.r),float(feedback.config.rabbit_hurt_radius_m)),"调试与扫掠共享实际胶囊参数"):return
	# 真实隐藏骨架采样：无需发生伤害即可验证轨迹缓存及攻击编号隔离。
	var debug_player:Dictionary=scene.game.snapshot().actors[0]
	sweep.debug_actor_id=int(debug_player.id)
	var sample:Dictionary={"actor_id":debug_player.id,"serial":1,"action_direction":Vector3.ZERO,"origin":scene.view.terrain.surface_position(debug_player.p,0.0),"forward":debug_player.f,"kind":0,"gear":3,"socket":0,"visual":"sword","blade":"sword_blade","animation":"sword_regular_a","phase":.48}
	var debug_result:PackedVector3Array=scene.view.sample_combat_pose(sample)
	if not check(debug_result.size()==4 and not sweep.debug_samples.is_empty(),"真实挂点采样"):return
	sample.actor_id=int(debug_player.id)+10000
	var npc_pose:PackedVector3Array=scene.view.sample_combat_pose(sample)
	if not check(npc_pose.size()==4 and npc_pose[0].is_equal_approx(debug_result[0]) and npc_pose[1].is_equal_approx(debug_result[1]),"同模型同姿态与控制者身份无关"):return
	sweep.begin_debug_attack(2)
	if not check(sweep.debug_samples.is_empty() and sweep.debug_contacts.is_empty(),"不同攻击轨迹隔离"):return
	debug_key.pressed=false
	root.push_input(debug_key,true)
	debug_key.pressed=true
	root.push_input(debug_key,true)
	if not check(not scene.view.combat_debug.panel.visible and sweep.debug_samples.is_empty() and not sweep.debug_enabled,"关闭调试清理缓存"):return
	var blade:PackedVector3Array=sweep.blade_points(scene.view.sweep_actor,"sword_blade",feedback.config)
	if not check(blade.size()==2 and blade[0].distance_to(blade[1])>.2,"剑刃真实骨骼挂点"):return
	if not check(scene.bindings.action_for("MouseLeft")=="primary_action","鼠标左键统一攻击"):return
	if not check(scene.view.resources.size()==scene.game.snapshot().resources.size(),"资源表现"): return
	var click:=InputEventMouseButton.new()
	click.position=Vector2(620,400)
	click.button_index=MOUSE_BUTTON_LEFT
	click.pressed=true
	root.push_input(click,true)
	if not check(scene.capture and scene.pending==[22] and scene.gestures.attack_key=="MouseLeft","按下立即提交接敌或蓄力"):return
	scene._physics_process(.02)
	if not check(int(scene.game.snapshot().attack.stage) in [1,5,6],"尚未释放已启动接敌或准备"):return
	click.pressed=false
	root.push_input(click,true)
	if not check(scene.pending==[23],"首次释放仅提交一次"):return
	scene._physics_process(.02)
	click.pressed=true
	root.push_input(click,true)
	click.pressed=false
	root.push_input(click,true)
	if not check(scene.pending==[22,23],"捕获后再次按下释放"):return
	scene.release_input()
	click.button_index=MOUSE_BUTTON_RIGHT
	click.pressed=true
	root.push_input(click,true)
	if not check(scene.bindings.pressed("secondary_action") and scene.pending.is_empty(),"右键仅按住副手"):return
	click.pressed=false
	root.push_input(click,true)
	if not check(not scene.bindings.pressed("secondary_action"),"松开右键释放副手"):return
	scene.release_input()
	while scene.game.snapshot().attack.stage>0:scene._physics_process(.02)
	# 新家园空手出生；明确穿戴后再检查建造锤、七槽卸装和快捷栏。
	var slots:Array=["nautilus_sword","nautilus_shield","nautilus_helmet","nautilus_chest","nautilus_leggings","nautilus_boots","nautilus_ring"]
	for row in scene.game.inventory().items:
		var slot:int=slots.find(row.definition)
		if slot>=0 and not check(scene.game.equip_item(row.id,slot)==0,"测试角色穿戴 "+str(row.definition)):return
	scene.refresh(false)
	var starter:Dictionary=scene.game.snapshot()
	# 从普通家园抽屉读取原生目录，切换旋转预览并确认取消不扣套件。
	var hammer_id:int=0
	var previous_main:int=0
	for item in scene.game.inventory().items:
		if item.slot==0:previous_main=int(item.id)
		if item.definition=="nautilus_construction_hammer":hammer_id=int(item.id)
	if not check(hammer_id>0 and previous_main>0 and scene.game.equip_item(hammer_id,0)==0 and scene.game.construction_tool_equipped(),"装备家园建造锤"):return
	scene.dispatch_action("primary_action","MouseLeft",false)
	if not check(scene.hud.panel.visible and scene.hud.tabs.current_tab==1 and scene.pending.is_empty(),"建造锤主手打开建造抽屉"):return
	if not check(scene.game.equip_item(previous_main,0)==0 and not scene.game.construction_tool_equipped(),"恢复原主手"):return
	var homestead=scene.hud.homestead
	homestead.draw_home(scene.game,starter)
	if not check(homestead.build_kind.item_count==5 and scene.game.home_process(5).input_count>0,"家园目录和丹方"):return
	homestead.build_kind.select(0)
	homestead.start_preview.pressed.emit()
	homestead.next_update=0
	scene.refresh(false)
	var initial_preview:Dictionary=scene.game.building_preview(1,0.)
	var rotated_preview:Dictionary=scene.game.building_preview(1,PI/4)
	if not check(scene.view.ghost_kind==1 and not initial_preview.is_empty() and not rotated_preview.is_empty() and initial_preview.f.distance_to(rotated_preview.f)>.1,"球面放置虚影与旋转"):return
	homestead.stop_preview()
	scene.hud.panel.hide()
	scene.refresh(false)
	if not check(scene.view.ghost_kind<0 and scene.game.snapshot().benches==starter.benches,"取消收回预览且保留物品"):return
	if not check(starter.berries==10 and starter.seeds==10 and starter.wood==20 and starter.stone==20 and starter.benches==2 and starter.cabins==2,"新家园初始物资"):return
	if not check(scene.game.inventory().items.size()==19,"全套初始物品"):return
	if not check(scene.view.art.entries.size()==19 and scene.view.actors[0].has_meta("clips") and scene.view.actors[0].has_meta("axe_head"),"模型、骨骼、持具"): return
	# 所有角色实例必须保留可见的蒙皮，且确实安装新动作，不接受仅回退基础动画。
	var player_model:Node3D=scene.view.actors[0]
	var animation_player:AnimationPlayer=player_model.get_meta("clips")
	var player_entry:Dictionary=scene.view.art.entries["player"]
	var action_count:=0
	for source in player_entry.animation_sources:action_count+=source.clips.size()
	var player_instances:Array[Node3D]=[player_model]
	player_instances.append_array(scene.hud.figures)
	for holder in player_instances:
		if not check(action_count>0 and int(holder.get_meta("external_action_count",0))==action_count,"角色、头像和背包安装完整独立动作"):return
		var visible_skin:=false
		for node in holder.find_children("*","MeshInstance3D",true,false):
			var mesh:=node as MeshInstance3D
			if mesh.mesh!=null and mesh.skin!=null and mesh.is_visible_in_tree() and mesh.get_aabb().size.length_squared()>0:visible_skin=true
		if not check(visible_skin,"角色、头像和背包可见蒙皮非空"):return
	if not check(animation_player.has_animation_library(&"actions"),"独立动作库"):return
	for pair in [[Vector3.LEFT,"dodge_left"],[Vector3.RIGHT,"dodge_right"],[Vector3.BACK,"dodge_backward"],[Vector3.FORWARD,"dodge_forward"]]:
		if not check(scene.view.step_dodge_clip(pair[0],Vector3.FORWARD,Vector3.UP)==pair[1],"方向动画映射 "+str(pair[1])):return
		if not check(animation_player.has_animation(StringName("actions/"+str(pair[1]))),"KayKit 闪避动画已安装 "+str(pair[1])):return
	var skeleton:=player_model.find_children("*","Skeleton3D",true,false)[0] as Skeleton3D
	var prepare=scene.view.jump_prepare
	if not check(is_instance_valid(prepare) and not prepare.target_rotations.is_empty(),"跳跃准备骨架及采样姿态有效"):return
	scene.view.art.animate(player_model,["walk_loop"],true)
	prepare.set_charge(.3,true,.2)
	var shallow:float=prepare.influence
	prepare.set_charge(1.0,true,.2)
	if not check(prepare.influence>shallow and prepare.influence<.5 and animation_player.current_animation=="Walk","蓄力增加姿态权重且步行动画不断"):return
	var moving_weight:float=prepare.influence
	prepare.set_charge(1.0,false,.2)
	if not check(prepare.influence>moving_weight,"静止蓄力幅度大于移动"):return
	prepare.set_charge(0.0,false,.02,true)
	if not check(prepare.influence==0.0 and not prepare.active,"起跳清除准备混合"):return
	# 每个新动作采样首、中、末段，检查骨骼没有飞离角色或塌缩。
	for source in player_entry.animation_sources:
		for wanted in source.clips:
			var action:=StringName("actions/"+str(wanted).to_lower())
			if not check(animation_player.has_animation(action),"独立动画 "+str(wanted)):return
			var clip:=animation_player.get_animation(action)
			if not check(clip.get_track_count()>0 and clip.length>0,"动作包含有效轨道 "+str(wanted)):return
			animation_player.play(action)
			for phase:float in [0.0,0.5,0.99]:
				animation_player.seek(clip.length*phase,true)
				skeleton.force_update_all_bone_transforms()
				for bone in skeleton.get_bone_count():
					var pose:=skeleton.get_bone_global_pose(bone)
					var position:=player_model.to_local(skeleton.to_global(pose.origin))
					var rest_scale:=skeleton.get_bone_global_rest(bone).basis.get_scale().abs()
					var pose_scale:=pose.basis.get_scale().abs()
					if not check(position.is_finite() and position.length()<10.0 and pose.basis.is_finite() and pose_scale.x>=rest_scale.x*.01 and pose_scale.y>=rest_scale.y*.01 and pose_scale.z>=rest_scale.z*.01,"动作骨骼变换有效 "+str(wanted)+"/"+skeleton.get_bone_name(bone)):return
	player_model.set_meta("pose","")
	scene.view.art.animate(player_model,["idle_loop"],true)
	if not check(animation_player.current_animation=="Idle","播放 UAL1 基础待机动作"):return
	scene.view.art.animate(player_model,["walk_loop"],true,-1.0,true)
	if not check(animation_player.current_animation=="Walk" and animation_player.get_playing_speed()<0,"倒退反向播放步行"):return
	scene.view.art.animate(player_model,["roll"],false,0.5)
	if not check(is_equal_approx(animation_player.current_animation_position,animation_player.get_animation("Roll").length*.5),"按闪避阶段采样翻滚"):return
	if not check(scene.view.star_nodes.size()==game.planets().size()-1,"宇宙星图"):return
	scene.view.overview()
	scene.view.draw_state(scene.game.snapshot(),1)
	if not check(scene.view.distance>140,"宇宙视角"):return
	scene.hud.show_tab(0)
	scene.hud.bag.draw_inventory(scene.game.inventory())
	if not check(scene.hud.bag.slots[0].tooltip_text.contains("剑"),"测试角色装备剑"):return
	# 通过 GUI 使用的输入处理路径验证：按下、移动、释放与独立模型旋转。
	var preview=scene.hud.bag
	var portrait_yaw:float=scene.hud.figures[0].rotation.y
	var world_forward:Vector3=scene.game.snapshot().actors[0].f
	var yaw_before:float=scene.hud.figures[1].rotation.y
	var press:=InputEventMouseButton.new()
	press.button_index=MOUSE_BUTTON_LEFT
	press.pressed=true
	if not check(preview.handle_preview_input(press) and preview.figure.mouse_default_cursor_shape==Control.CURSOR_MOVE,"人物预览开始拖动"):return
	var motion:=InputEventMouseMotion.new()
	motion.button_mask=MOUSE_BUTTON_MASK_LEFT
	motion.relative=Vector2(100,0)
	if not check(preview.handle_preview_input(motion),"人物预览处理拖动"):return
	var preview_yaw:float=scene.hud.figures[1].rotation.y
	if not check(absf(preview_yaw-yaw_before)>.1 and scene.hud.figures[0].rotation.y==portrait_yaw and scene.game.snapshot().actors[0].f.is_equal_approx(world_forward),"仅旋转装备预览"):return
	press.pressed=false
	preview.handle_preview_input(press)
	if not check(not preview.handle_preview_input(motion) and preview.figure.mouse_default_cursor_shape==Control.CURSOR_DRAG and scene.hud.figures[1].rotation.y==preview_yaw,"松开后停止旋转"):return
	for row in scene.view.art.entries.values():
		if not check(ResourceLoader.exists("res://art/"+str(row.file),"PackedScene"),"缺少导入模型 "+str(row.file)):return
	# 键位草稿、冲突、持久化与恢复默认独立于世界存档。
	# 检查七槽真实穿戴、卸下、再次穿戴与属性变化。
	var initial_pack:Dictionary=scene.game.inventory()
	var occupied:=0
	for item in initial_pack.items:
		if item.slot>=0:occupied+=1
	if not check(occupied==7 and scene.game.snapshot().attributes.defense>0,"七槽同时穿戴"):return
	# 与原生拖放回调共用的校验和提交路径；不伪造物品、不直接改 UI 状态。
	var bag=scene.hud.bag
	# 核对真实初始物品的全部图标，不只检查 texture 非空。
	var skin=preload("res://ui/skin.gd")
	if not check(bag.ITEM_ICONS.size()==24 and initial_pack.items.size()==19,"全部物品图标映射"):return
	for row in initial_pack.items:
		var key:String=row.definition.trim_prefix("nautilus_")
		if not check(bag.ITEM_ICONS.has(key),"未映射物品 "+key):return
		var texture:Texture2D=bag.item_icon(row.definition)
		if not check(texture==skin.item_texture(bag.ITEM_ICONS[key]),"物品独立纹理 "+key):return
		if row.slot>=0:
			if not check(bag.slot_images[row.slot].texture==texture,"装备槽使用物品实际图标 "+key):return
	for name_text in skin.ITEM_NAMES:
		var texture:Texture2D=skin.item_texture(name_text)
		if not check(texture.get_width()==96 and texture.get_height()==96,"图标尺寸 "+name_text):return
		# 无窗口也可用 CPU 解析 SVG 并检查 Alpha；有渲染设备时额外核对导入纹理。
		var pixels:=Image.new()
		var raw:=FileAccess.get_file_as_string("res://ui/item_icons/"+str(name_text)+".svg")
		if not check(pixels.load_svg_from_string(raw)==OK and pixels.get_used_rect().get_area()>0,"SVG 不是空白 "+name_text):return
		var imported:Image=texture.get_image()
		if imported!=null and not imported.is_empty():
			if not check(imported.get_used_rect().get_area()>0,"导入纹理不是空白 "+name_text):return
	# user:// SVG 从未被编辑器导入，验证无导入缓存也能直接创建独立图标。
	var unimported_path:="user://smoke-icon-%s.svg"%OS.get_process_id()
	var source:=FileAccess.open(unimported_path,FileAccess.WRITE)
	if not check(source!=null,"创建未导入图标样本"):return
	source.store_string(FileAccess.get_file_as_string("res://ui/item_icons/gear_helmet.svg"))
	source.close()
	var uncached:Texture2D=skin.load_item_texture(unimported_path)
	DirAccess.remove_absolute(unimported_path)
	if not check(uncached!=null and uncached.get_width()==96 and uncached.get_height()==96,"无需导入缓存即可加载 SVG"):return
	var defense:float=scene.game.snapshot().attributes.defense
	var helmet:Dictionary={}
	for item in initial_pack.items:
		if item.definition=="nautilus_helmet":helmet=item
	if not check(not helmet.is_empty(),"头盔实例"):return
	var worn:Dictionary={"id":helmet.id,"slot":2}
	if not check(bag.can_drop_bag(Vector2.ZERO,worn),"装备拖回背包可卸下"):return
	bag.drop_bag(Vector2.ZERO,worn,2,19)
	if not check(bag.item_by_id(helmet.id).bag_index==2 and bag.item_by_id(helmet.id).slot_index==19,"卸到指定背包格"):return
	if not check(scene.game.snapshot().attributes.defense<defense and bag.slot_images[2].texture==bag.slot_icon(2),"卸下后恢复槽位轮廓"):return
	var in_bag:Dictionary={"id":helmet.id,"slot":-1}
	if not check(not bag.can_drop_slot(Vector2.ZERO,in_bag,0) and bag.can_drop_slot(Vector2.ZERO,in_bag,2),"错槽拒绝、正确槽接受"):return
	bag.drop_slot(Vector2.ZERO,in_bag,0)
	if not check(bag.slot_images[2].texture==bag.slot_icon(2),"错槽不改变装备"):return
	bag.drop_slot(Vector2.ZERO,in_bag,2)
	if not check(scene.game.snapshot().attributes.defense==defense and bag.slot_images[2].texture==bag.item_icon("nautilus_helmet"),"拖放穿戴恢复实际图标"):return
	if not check(scene.hud.figures[1].rotation.y==preview_yaw,"换装保持预览角度"):return
	# 普通材料跨包及格号移动，名称写入权威存档。
	var wood:Dictionary={}
	for item in scene.game.inventory().items:
		if item.definition=="nautilus_wood":wood=item
	bag.drop_bag(Vector2.ZERO,{"id":wood.id,"slot":-1},2,17)
	if not check(bag.item_by_id(wood.id).bag_index==2 and bag.item_by_id(wood.id).slot_index==17,"材料跨包"):return
	if not check(scene.game.rename_bag(2,"材料")==0,"背包重命名"):return
	scene.refresh(false)
	bag.select_bag(2)
	if not check(bag.items.get_child_count()==30 and bag.items.get_child(17).tooltip_text.contains("木"),"格号真实绘制"):return
	bag.select_bag(0)
	# 真实背包拖放协议、数字键、换装中点、技能提示与右键清空。
	scene.view.distance=scene.view.HOME_DISTANCE
	scene.view.wanted=scene.view.distance
	scene.refresh(false)
	var bar=scene.hud.quickbar
	if not check(bar.visible and bar.editing and bar.assigned==PackedInt64Array([0,0,0,0]),"自由槽初始为空"):return
	var bow:Dictionary={}
	for row in scene.game.inventory().items:
		if row.definition=="nautilus_bow":bow=row
	var payload:Dictionary={"id":bow.id,"slot":bow.slot,"bag":bow.bag_index,"cell":bow.slot_index}
	if not check(bar.can_drop(Vector2.ZERO,payload,2) and not bar.can_drop(Vector2.ZERO,worn,2),"主手拖放筛选"):return
	bar.drop(Vector2.ZERO,payload,2)
	bar.drop(Vector2.ZERO,{"quickslot":2,"item_id":bow.id},1)
	if not check(bar.assigned==PackedInt64Array([0,bow.id,0,0]) and scene.game.inventory().items.size()==19,"快捷槽换位不转移物品"):return
	send_key(KEY_2,true)
	send_key(KEY_2,false)
	if not check(scene.pending.is_empty(),"背包中数字键不换装"):return
	scene.hud.panel.hide()
	send_key(KEY_2,true)
	send_key(KEY_2,false)
	if not check(scene.pending==[25],"数字键选择对应快捷槽"):return
	for i in 7:scene._physics_process(.02)
	if not check(scene.game.snapshot().quickbar.held==3 and scene.view.weapon_change.active and scene.view.weapon_change.influence>.85 and scene.view.weapon_change.clip_name==scene.game.snapshot().combat_actors[scene.game.snapshot().actors[0].id].switch_animation,"收刀时仍握剑且配置上半身动作生效"):return
	scene._physics_process(.02)
	if not check(scene.game.snapshot().quickbar.held==5 and bar.skills.text.contains("拉弓") and bar.skills.text.contains("瞄准"),"动作中点更换主手及提示"):return
	for i in 8:scene._physics_process(.02)
	if not check(not scene.view.weapon_change.active,"拔出后恢复移动姿势"):return
	var before_archery:PackedByteArray=scene.game.save_data()
	scene.dispatch_action("secondary_action","MouseRight",false)
	scene.dispatch_action("primary_action","MouseLeft",false)
	for i in 32:scene._physics_process(.02)
	if not check(scene.reticle.visible and scene.reticle.charge>=1 and scene.view.actors[0].get_meta("pose")=="ranged_bow_draw","举弓与满弓反馈"):return
	scene.view.rotate_view(Vector2(0,-155))
	scene._physics_process(.02)
	scene.release_key("MouseLeft")
	scene._physics_process(.02)
	if not check(scene.game.snapshot().arrows.size()==1 and scene.view.arrow_nodes.size()==1,"松手立即产生可见飞行箭"):return
	for i in 50:scene._physics_process(.02)
	if not check(scene.game.snapshot().arrows.is_empty(),"箭飞出射程后回收"):return
	scene.dispatch_action("primary_action","MouseLeft",false)
	scene._physics_process(.02)
	scene.dispatch_action("dodge","Alt",false)
	scene.release_key("MouseLeft")
	scene._physics_process(.02)
	if not check(scene.game.snapshot().dodge_phase>=0 and scene.game.snapshot().arrows.is_empty() and not scene.reticle.visible,"翻滚取消拉弓"):return
	scene.release_key("Alt")
	scene.release_key("MouseRight")
	if not check(scene.game.restore_data(before_archery)==0,"恢复射箭用例前的商店位置"):return
	scene.refresh(true)
	scene.hud.show_tab(0)
	scene.refresh(false)
	var clear_event:=InputEventMouseButton.new()
	clear_event.button_index=MOUSE_BUTTON_RIGHT
	clear_event.pressed=true
	bar.slot_input(clear_event,1)
	if not check(bar.assigned[1]==0 and scene.game.snapshot().quickbar.held==5,"右键清槽保留手中武器"):return
	var bindings=scene.bindings
	if not check(bindings.action_for("KeyW")=="walk_forward" and bindings.assign(bindings.current,"inventory",0,"KeyW").is_empty(),"默认与冲突检测"):return
	if not check(bindings.assign(bindings.current,"inventory",0,"Tab").inventory==["Tab","KeyB"],"同动作备用键互换"):return
	# 真实设置控件捕获键位，不经过 C++ 业务输入。
	scene.open_settings()
	scene.hud.settings.begin_capture("inventory",0)
	var event:=InputEventKey.new()
	event.physical_keycode=KEY_J
	event.pressed=true
	if not check(scene.hud.settings.handle(event) and scene.hud.settings.draft.inventory[0]=="KeyJ","设置捕获键位"):return
	scene.hud.settings.save()
	if not check(bindings.action_for("KeyJ")=="inventory" and not scene.hud.settings.visible,"设置保存"):return
	var changed:Dictionary=bindings.assign(bindings.current,"inventory",0,"KeyW",true)
	if not check(bindings.save(changed) and bindings.action_for("KeyW")=="inventory","修改绑定"):return
	var restored=preload("res://input/bindings.gd").new()
	restored.path=bindings.path
	if not check(restored.load_defaults("res://input/defaults.yaml") and restored.action_for("KeyW")=="inventory","键位持久化"):return
	if not check(bindings.save(bindings.defaults),"恢复默认"):return
	DirAccess.remove_absolute(bindings.path)
	# 与网页相同的采摘、出售、买种子、买工具和装备命令。
	for action in [1,6,7,8,9]:
		scene.game.submit(0,0,0,action)
		scene.game.advance(20)
	var equipped:Dictionary=scene.game.snapshot()
	if not check(equipped.shop.gold==21 and equipped.seeds==11 and equipped.attributes.attack==9,"交易和装备"):return
	for action in [17,9]:
		scene.game.submit(0,0,0,action)
		scene.game.advance(20)
		if not check(scene.game.snapshot().attributes.attack==(5 if action==17 else 9),"主手双向切换"):return
	if not check(scene.save_game(),"写入桌面存档"):return
	scene.set_physics_process(false)
	var next=load("res://main.tscn").instantiate()
	next.save_path=temp_save
	next.bindings.path=scene.bindings.path
	root.add_child(next)
	if not check(next.hud.intro.visible and next.hud.intro.continue_button.visible and not next.ready_to_play,"有存档时仍可选星球"):return
	var previous_save:=FileAccess.get_file_as_bytes(temp_save)
	next.hud.intro.cards[0].pressed.emit()
	if not check(next.hud.intro.replace_dialog.visible,"覆盖存档前确认"):return
	next.hud.intro.replace_dialog.get_cancel_button().pressed.emit()
	await process_frame
	if not check(not next.hud.intro.replace_dialog.visible and FileAccess.get_file_as_bytes(temp_save)==previous_save and not next.ready_to_play,"取消创建保留进度"):return
	next.hud.intro.continue_button.pressed.emit()
	if not check(next.ready_to_play and next.game.snapshot().shop.gold==21 and next.game.snapshot().equipped,"重启读取家园"):return
	# 用真实按键事件验证解锁鼠标、关菜单、远景下的移动。
	if root.has_focus():
		next.view.distance=100
		next.hud.show_tab(0)
		var start:Vector3=next.game.snapshot().actors[0].p
		send_key(KEY_UP,true)
		next._physics_process(.02)
		if not check(not start.is_equal_approx(next.game.snapshot().actors[0].p),"打开背包时可继续移动"):return
		start=next.game.snapshot().actors[0].p
		next.hud.show_tab(0)
		next._physics_process(.02)
		send_key(KEY_UP,false)
		if not check(not start.is_equal_approx(next.game.snapshot().actors[0].p),"关闭面板后方向键立即移动"):return
		var facing:Vector3=next.game.snapshot().actors[0].f
		send_key(KEY_A,true)
		next._physics_process(.02)
		send_key(KEY_A,false)
		if not check(not facing.is_equal_approx(next.game.snapshot().actors[0].f),"未捕获鼠标时 A 键转向"):return
		print("Nautilus keyboard movement OK")
	var dest:int=0
	for planet in next.game.planets():
		if planet.status==0:
			dest=planet.id
			break
	next.travel(dest,1)
	if not check(next.game.snapshot().home_id==dest and next.active_planet==dest,"迁居与地形重建"):return
	next.release_input()
	if not check(not next.capture,"失焦释放鼠标"):return
	var replacement=load("res://main.tscn").instantiate()
	replacement.save_path=temp_save
	replacement.bindings.path=scene.bindings.path
	root.add_child(replacement)
	replacement.hud.intro.cards[3].pressed.emit()
	replacement.hud.intro.replace_dialog.get_ok_button().pressed.emit()
	if not check(replacement.ready_to_play and replacement.game.snapshot().style==4,"确认后创建冰雪家园"):return
	var winter = replacement.view.terrain.material_override
	if not check(winter is ShaderMaterial and winter.shader == preload("res://snow_ground.gdshader"),"冰雪地形材质"):return
	for slot in ["powder","snow_normal","worn_snow","ice","ice_normal","fractures"]:
		if not check(winter.get_shader_parameter(slot) is Texture2D,"冰雪贴图 "+slot):return
	var pine_source := preload("res://art/snow_pine/pine.glb").instantiate()
	var rock_source := preload("res://art/snow_rock/rock.glb").instantiate()
	var pine: Mesh = pine_source.find_children("*","MeshInstance3D",true,false)[0].mesh
	var rock: Mesh = rock_source.find_children("*","MeshInstance3D",true,false)[0].mesh
	pine_source.free()
	rock_source.free()
	var winter_resources: Array = replacement.game.snapshot().resources
	for i in winter_resources.size():
		var prop = replacement.view.resources[i].get_child(0)
		if not check(prop is MeshInstance3D and prop.mesh == (pine if winter_resources[i].kind == 1 else rock),"冰雪木石采集点模型"):return
	replacement.game = NautilusBridge.new()
	replacement.new_home(42,2)
	var sea_material = replacement.view.terrain.material_override
	if not check(sea_material is ShaderMaterial and sea_material.get_shader_parameter("sand") is Texture2D and sea_material.get_shader_parameter("waves") is Texture2D,"海岸沙地与水纹导入"):return
	var palm_count := 0
	var ocean_resources: Array = replacement.game.snapshot().resources
	for i in ocean_resources.size():
		if ocean_resources[i].kind != 1: continue
		var palm = replacement.view.resources[i].get_child(0)
		if not check(palm is MeshInstance3D and palm.mesh != null,"海岛木材点棕榈网格"):return
		palm_count += 1
	if not check(palm_count > 0,"海岛木材点可见"):return
	replacement.game = NautilusBridge.new()
	replacement.new_home(42,3)
	var dune = replacement.view.terrain.material_override
	if not check(dune is ShaderMaterial and dune.get_shader_parameter("sand") is Texture2D and dune.get_shader_parameter("ridges") is Texture2D,"沙地颜色与风纹法线导入"):return
	var desert_resources: Array = replacement.game.snapshot().resources
	for i in desert_resources.size():
		var visible_model = replacement.view.resources[i].get_child(0)
		if desert_resources[i].kind != 1:
			if not check(visible_model is MeshInstance3D and visible_model.mesh != null,"沙漠石材点显示砂岩"):return
	DirAccess.remove_absolute(temp_save)
	print("Nautilus Godot smoke OK")
	quit(0)
