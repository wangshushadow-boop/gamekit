extends SceneTree
# 无窗口验证真实 C++ 会话、快照、连续移动、存档以及 Godot 场景初始化。
func _initialize() -> void:
	call_deferred("run")

func check(condition: bool, message: String) -> bool:
	if not condition:
		push_error(message)
		quit(1)
	return condition

func run() -> void:
	var game = NautilusBridge.new()
	if not check(game.start(preload("res://data_paths.gd").data_root(),42,1)==0,"初始化失败"): return
	if not check(game.spatial_smoke(),"Godot 原生空间查询"):return
	if not check(game.enable_planet_physics()==0,"启用与服务端相同的 Jolt 物理"):return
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
	change_scene_to_file("res://startup.tscn")
	for i in 5:await process_frame
	if not check(current_scene!=null and current_scene.scene_file_path=="res://lan/client.tscn","默认进入联机客户端"):return
	print("Nautilus Godot smoke OK")
	quit()
