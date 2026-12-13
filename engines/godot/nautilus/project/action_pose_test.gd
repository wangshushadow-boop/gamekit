extends SceneTree
func _initialize()->void:call_deferred("run")

func run()->void:
	var game:=NautilusBridge.new()
	if game.start(preload("res://data_paths.gd").data_root(),42,0,22,true)!=0:
		push_error("无法读取姿态测试装备目录")
		quit(1)
		return
	# 按正式定义取得装备编号和挂点，避免目录重排后采样了错误的装备。
	var gears:={}
	var id:=1
	while true:
		var gear:=game.gear_info(id)
		if gear.is_empty():break
		gears[gear.definition]=id
		id+=1
	var view=preload("res://world_view.gd").new()
	root.add_child(view)
	var visible_actor:Node3D=view.art.instantiate("player")
	view.add_child(visible_actor)
	var visual:Dictionary=view.make_combat_visuals(visible_actor,Vector3.UP)
	var actor:Node3D=view.art.instantiate("player")
	view.add_child(actor)
	view.sweep_actor=actor
	var up:=Vector3.UP
	var front:=Vector3.FORWARD
	for row in [["sword","sword_regular_a",0],["axe","treechopping_loop",0],["bow","ranged_bow_draw",2]]:
		var gear_id:=int(gears.get("nautilus_"+str(row[0]),0))
		if not gear_id or game.gear_info(gear_id).attack_socket!=row[2]:
			push_error("未找到预期装备挂点 "+str(row))
			quit(1)
			return
		var q:Dictionary={"actor_id":100,"gear":gear_id,"serial":1,"kind":0,"origin":up*256,"forward":front,"action_direction":Vector3.ZERO,"socket":row[2],"visual":row[0],"blade":"","animation":row[1],"phase":.48}
		var level:PackedVector3Array=view.sample_combat_pose(q)
		if level.size()!=4:push_error("missing neutral socket "+str(row));quit(1);return
		q.action_direction=(front+up*.65).normalized()
		var raised:PackedVector3Array=view.sample_combat_pose(q)
		if raised.size()!=4 or raised[0].distance_to(level[0])<.01:push_error("upper body did not turn "+str(row));quit(1);return
		visible_actor.global_transform=actor.global_transform
		view.art.set_equipment(visible_actor,[row[0]])
		view.art.animate(visible_actor,[row[1]],false,.48)
		visual.aim_pose.direction=q.action_direction
		visual.aim_pose.attack_socket=row[2]
		if row[2]==2:
			visual.bow.configure(visible_actor)
			visual.bow.update(q.action_direction,up,front,.48,true)
		await process_frame
		await process_frame
		var mount:Node3D=visible_actor.get_meta("bow_mount" if row[2]==2 else "weapon_mount")
		if mount.global_position.distance_to(raised[0])>.002:
			push_error("可见挂点与判定不一致 "+str(row)+" "+str(mount.global_position-raised[0]));quit(1);return
		if row[2]==2 and -mount.global_basis.x.normalized().dot(q.action_direction)<.999:
			push_error("可见弓未对准动作方向");quit(1);return
		if row[2]==2 and -raised[1].dot(q.action_direction)<.999:push_error("bow sight disagrees");quit(1);return
		q.action_direction=Vector3.ZERO
		var restored:PackedVector3Array=view.sample_combat_pose(q)
		if not restored[0].is_equal_approx(level[0]):push_error("pose accumulated "+str(row));quit(1);return
		print("verified ",row[0]," socket delta ",raised[0]-level[0])
	quit(0)
