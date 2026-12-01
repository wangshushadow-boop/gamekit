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
	if not check(game.start(preload("res://main.gd").data_root(),42,1)==0,"初始化失败"): return
	var state: Dictionary = game.snapshot()
	if not check(state.actors.size()==4 and state.attributes.health>0,"角色快照"): return
	if not check(game.terrain().heights.size()==129*65 and game.scenery().size()>100,"地形及障碍目录"): return
	if not check(game.inventory().items.size()>0 and game.planets().size()>0,"背包和星球目录"): return
	if not check(game.submit(1,0,0,0)==0 and game.advance(100)==5,"模拟固定步"): return
	var after: Dictionary = game.snapshot()
	if not check(after.tick==state.tick+5 and after.actors[0].p.distance_to(state.actors[0].p)>0.001,"真实移动"): return
	var data: PackedByteArray = game.save_data()
	if not check(not data.is_empty(),"生成存档"): return
	game.advance(100)
	if not check(game.restore_data(data)==0 and game.snapshot().universe_tick==after.universe_tick and game.snapshot().actors[0].p.is_equal_approx(after.actors[0].p),"存档恢复"): return
	var scene = load("res://main.tscn").instantiate()
	var temp_save:="user://smoke-%s.yaml"%OS.get_process_id()
	scene.save_path=temp_save
	root.add_child(scene)
	await process_frame
	if not check(scene.hud.intro.visible,"首次家园选择"):return
	scene.new_home(42,1)
	if not check(scene.ready_to_play and scene.view.actors.size()==4,"场景初始化"): return
	if not check(scene.view.resources.size()==scene.game.snapshot().resources.size(),"资源表现"): return
	if not check(scene.view.art.entries.size()==19 and scene.view.actors[0].has_meta("clips") and scene.view.actors[0].has_meta("axe_head"),"模型、骨骼、持具"): return
	if not check(scene.view.star_nodes.size()==game.planets().size()-1,"宇宙星图"):return
	scene.view.overview()
	scene.view.draw_state(scene.game.snapshot(),1)
	if not check(scene.view.distance>140,"宇宙视角"):return
	scene.hud.show_tab(0)
	scene.hud.draw_inventory(scene.game.inventory())
	if not check(scene.hud.equipment.text.contains("工具"),"装备界面"):return
	for row in scene.view.art.entries.values():
		if not check(ResourceLoader.exists("res://art/"+str(row.file),"PackedScene"),"缺少导入模型 "+str(row.file)):return
	# 与网页相同的采摘、出售、买种子、买工具和装备命令。
	for action in [1,6,7,8,9]:
		scene.game.submit(0,0,0,action)
		scene.game.advance(20)
	var equipped:Dictionary=scene.game.snapshot()
	if not check(equipped.shop.gold==6 and equipped.seeds==1 and equipped.attributes.attack==9,"交易和装备"):return
	if not check(scene.save_game(),"写入桌面存档"):return
	var next=load("res://main.tscn").instantiate()
	next.save_path=temp_save
	root.add_child(next)
	if not check(next.ready_to_play and next.game.snapshot().shop.gold==6 and next.game.snapshot().equipped,"重启读取家园"):return
	var dest:int=0
	for planet in next.game.planets():
		if planet.status==0:
			dest=planet.id
			break
	next.travel(dest,1)
	if not check(next.game.snapshot().home_id==dest and next.active_planet==dest,"迁居与地形重建"):return
	next.release_input()
	if not check(not next.capture,"失焦释放鼠标"):return
	DirAccess.remove_absolute(temp_save)
	print("Nautilus Godot smoke OK")
	quit(0)
