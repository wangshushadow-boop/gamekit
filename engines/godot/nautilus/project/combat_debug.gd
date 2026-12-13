extends Node3D
# 只读诊断表现。一个 ImmediateMesh 批量绘制，不在每个固定步创建碰撞对象。
const CAPSULE_COLOR=Color(.15,.9,1.0,.85)
const TARGET_COLOR=Color(1.0,.9,.15,1)
const BLADE_COLOR=Color(1.0,.45,.12,.85)
const EQUIPPED_COLOR=Color(.95,.95,1)
const GUARD_COLOR=Color(.85,.45,1)
const BOW_COLOR=Color(.4,.65,1)
const BowVisual=preload("res://bow_visual.gd")
const CONTACT_COLOR=Color(.2,1.0,.3,1)
const STAGES=["待机","接敌","前摇","有效攻击","收招","准备","蓄力"]
var enabled:bool=false
var mesh:=ImmediateMesh.new()
var geometry:=MeshInstance3D.new()
var enemy_labels:Array[Label3D]=[]
var panel:=PanelContainer.new()
var session:=Label.new()
var label:=Label.new()
var last_logged_serial:int=0
var layer:=CanvasLayer.new()
var material:=StandardMaterial3D.new()

func _ready()->void:
	material.shading_mode=BaseMaterial3D.SHADING_MODE_UNSHADED
	material.vertex_color_use_as_albedo=true
	material.transparency=BaseMaterial3D.TRANSPARENCY_ALPHA
	material.no_depth_test=true
	geometry.mesh=mesh
	add_child(geometry)
	layer.layer=8
	add_child(layer)
	layer.add_child(panel)
	panel.set_anchors_and_offsets_preset(Control.PRESET_TOP_RIGHT)
	panel.offset_left=-355
	panel.offset_right=-12
	panel.offset_top=12
	panel.offset_bottom=12
	panel.mouse_filter=Control.MOUSE_FILTER_IGNORE
	var style:=StyleBoxFlat.new()
	style.bg_color=Color(.03,.06,.08,.88)
	style.content_margin_left=10
	style.content_margin_right=10
	style.content_margin_top=8
	style.content_margin_bottom=8
	panel.add_theme_stylebox_override("panel",style)
	var rows:=VBoxContainer.new()
	rows.mouse_filter=Control.MOUSE_FILTER_IGNORE
	panel.add_child(rows)
	for row:Label in [session,label]:
		row.add_theme_font_size_override("font_size",14)
		row.mouse_filter=Control.MOUSE_FILTER_IGNORE
		rows.add_child(row)
	set_enabled(false)

func set_enabled(value:bool)->void:
	enabled=value
	panel.visible=value
	geometry.visible=value
	reset()

func reset()->void:
	for tag in enemy_labels:tag.hide()
	mesh.clear_surfaces()
	last_logged_serial=0
	label.text=""

func enemy_tag(index:int,id:int,player_id:int,shape:Dictionary,normal:Vector3)->void:
	if index==enemy_labels.size():
		var node:=Label3D.new()
		node.billboard=BaseMaterial3D.BILLBOARD_ENABLED
		node.no_depth_test=true
		node.font_size=32
		node.pixel_size=0.004
		geometry.add_child(node)
		enemy_labels.append(node)
	var tag:=enemy_labels[index]
	var target:=int(shape.target_id)
	var name_text:="无" if target==0 else ("玩家 #%d"%target if target==player_id else "#%d"%target)
	tag.text="#%d · %s\n仇恨目标 %s"%[id,shape.ai_state,name_text]
	if int(shape.last_enemy)!=0:
		tag.text+="\n上次脱战 #%d · %s"%[shape.last_enemy,shape.disengage_reason]
	tag.global_position=Vector3(shape.b)+normal*(float(shape.r)+.45)
	tag.show()

func line(a:Vector3,b:Vector3,color:Color)->void:
	mesh.surface_set_color(color)
	mesh.surface_add_vertex(to_local(a))
	mesh.surface_set_color(color)
	mesh.surface_add_vertex(to_local(b))

# 球面弧长与 AI 距离一致，每个顶点贴合当地地形。
func discovery_sector(terrain:Node3D,normal:Vector3,forward:Vector3,angle:float,span:float)->void:
	if angle<=0 or angle>=PI:return
	var axis:=normal.cross(forward).normalized().rotated(normal,-span*.5)
	var edge:=normal.rotated(axis,angle)
	var previous:Vector3=terrain.surface_position(edge,.06)
	for i in range(1,33):
		var point:Vector3=terrain.surface_position(edge.rotated(normal,span*i/32.0),.06)
		line(previous,point,Color("ff69b4"))
		previous=point
	for side:Vector3 in [axis,axis.rotated(normal,span)]:
		previous=terrain.surface_position(normal,.06)
		for i in range(1,17):
			var point:Vector3=terrain.surface_position(normal.rotated(side,angle*i/16.0),.06)
			line(previous,point,Color("ff69b4"))
			previous=point

func ring(center:Vector3,x:Vector3,y:Vector3,r:float,color:Color)->void:
	for i in range(16):
		var a:float=TAU*float(i)/16.0
		var b:float=TAU*float(i+1)/16.0
		line(center+r*(x*cos(a)+y*sin(a)),center+r*(x*cos(b)+y*sin(b)),color)

func capsule(shape:Dictionary,color:Color)->void:
	var a:Vector3=shape.a
	var b:Vector3=shape.b
	var up:Vector3=shape.get("up",(b-a).normalized())
	var r:float=shape.r
	var x:Vector3=up.cross(Vector3.RIGHT if absf(up.x)<.9 else Vector3.FORWARD).normalized()
	var y:Vector3=up.cross(x).normalized()
	ring(a,x,y,r,color)
	ring(b,x,y,r,color)
	for axis:Vector3 in [x,y,-x,-y]:
		line(a+axis*r,b+axis*r,color)
		for j in range(8):
			var t:float=PI*.5*float(j)/8.0
			var next:float=PI*.5*float(j+1)/8.0
			line(a+r*(axis*cos(t)-up*sin(t)),a+r*(axis*cos(next)-up*sin(next)),color)
			line(b+r*(axis*cos(t)+up*sin(t)),b+r*(axis*cos(next)+up*sin(next)),color)

func guard_box(frame:Transform3D,center:Vector3,half_size:Vector3)->void:
	for i in range(8):
		var corner:=center+Vector3(half_size.x if i&1 else -half_size.x,half_size.y if i&2 else -half_size.y,half_size.z if i&4 else -half_size.z)
		for axis in range(3):
			if i&(1<<axis):continue
			var other:=corner
			other[axis]+=2.0*half_size[axis]
			line(frame*corner,frame*other,GUARD_COLOR)

func draw_weapon(actor:Node3D,item:Dictionary,sweep:RefCounted,direction:Vector3,up:Vector3,facing:Vector3)->void:
	if item.has("guard_center"):
		var guard:Transform3D=actor.global_transform if int(item.guard_socket)==3 else sweep.socket_transform(actor,item.guard_socket,item.visual)
		if absf(guard.basis.determinant())>.000001:guard_box(guard,item.guard_center,item.guard_half)
	if not item.has("blade_a") and not item.has("projectile_origin"):return
	var frame:Transform3D=sweep.socket_transform(actor,item.attack_socket,item.visual)
	if absf(frame.basis.determinant())<.000001:return
	if item.has("blade_a"):
		capsule({"a":frame*Vector3(item.blade_a),"b":frame*Vector3(item.blade_b),"r":item.blade_radius},EQUIPPED_COLOR)
	else:
		if int(item.attack_socket)==2 and not direction.is_zero_approx():
			frame.basis=BowVisual.aim_basis(direction,up,facing)
		var origin:Vector3=frame*Vector3(item.projectile_origin)
		for axis:Vector3 in [Vector3.RIGHT,Vector3.UP,Vector3.FORWARD]:
			line(origin-axis*.07,origin+axis*.07,BOW_COLOR)

func summary(info:Dictionary)->String:
	if int(info.get("status",0))==0:return "尚无攻击记录"
	if int(info.status)==3:return "动作取消"
	if int(info.applied_hits)>0:return "已结算命中"
	if int(info.status)==1:return "动作执行中"
	if int(info.geometry_contacts)>0:return "几何接触后未结算（检查拒绝计数）"
	if int(info.sweep_calls)>0 and int(info.candidate_samples)>0:return "扫掠未接触受击胶囊"
	if int(info.sweep_calls)>0:return "有效窗口无候选（距离/死亡/去重）"
	if int(info.selection_occluded)>0:return "选敌存在障碍遮挡"
	if int(info.selection_angle)>0:return "选敌存在角度剔除"
	return "无扫掠记录（空挥/采集/直接结算）"

func describe_attack(attack:Dictionary,info:Dictionary,target_id:int)->void:
	# 联机帧只含可见动作，不将未下发的服务端判定显示为零。
	if info.is_empty():
		label.text="动作 · %s  %s"%[STAGES[clampi(int(attack.stage),0,STAGES.size()-1)],str(attack.animation)]
		return
	var completed:Dictionary=attack.get("last_debug",{})
	var completed_serial:int=int(completed.get("serial",0))
	label.text="阶段：%s  %s\n目标 ID：%s  距离 %.2f / %.2f m\n附近选敌 %d  遮挡 %d  角度 %d\n扫掠 %d  候选 %d  接触 %d\n拒绝：距离 %d  遮挡 %d  其他 %d\n实际命中 %d\n结果：%s\n青：受击体  黄：目标\n橙：刀刃采样  绿：几何接触"%[
		STAGES[clampi(int(attack.stage),0,STAGES.size()-1)],str(attack.animation),str(target_id) if target_id!=0 else "无",
		float(info.get("target_distance_m",0)),float(info.get("attack_range_m",0)),
		int(info.get("near_targets",0)),int(info.get("selection_occluded",0)),int(info.get("selection_angle",0)),
		int(info.get("sweep_calls",0)),int(info.get("candidate_samples",0)),int(info.get("geometry_contacts",0)),
		int(info.get("range_rejected",0)),int(info.get("occluded_rejected",0)),int(info.get("other_rejected",0)),
		int(info.get("applied_hits",0)),summary(info)]
	label.text+="\n装备预览　白：刀刃　紫：格挡盒　蓝十字：发射点\n橙色胶囊：最近采样　蓝线：在场箭矢朝向"
	if completed_serial>0 and completed_serial!=last_logged_serial:
		print("[开发] 动作 #",completed_serial," · ",summary(completed))
		last_logged_serial=completed_serial

func draw(state:Dictionary,terrain:Node3D,sweep:RefCounted,config:Dictionary,actors:Array[Node3D],near_view:bool)->void:
	if not enabled:return
	var attack:Dictionary=state.attack
	var info:Dictionary=attack.get("debug",{})
	var target_id:int=int(info.get("target_id",0))
	sweep.begin_debug_attack(int(info.get("serial",attack.get("serial",0))))
	describe_attack(attack,info,target_id)
	mesh.clear_surfaces()
	for tag in enemy_labels:tag.hide()
	var tag_count:=0
	if not near_view or config.is_empty():return
	var player:Dictionary=state.actors[0]
	var up:Vector3=Vector3(player.p).normalized()
	var start:Vector3=terrain.surface_position(up,.75+float(state.height))
	var range_m:float=float(config.get("debug_radius_m",12.0))
	if not info.is_empty():label.text+="\n粉色扇形　敌人主动发现范围（仍需视线无遮挡）"
	mesh.surface_begin(Mesh.PRIMITIVE_LINES,material)
	# 至少两顶点，确保没有怪物或采样时仍有合法绘制面。
	line(start,start+Vector3(player.f)*.6,TARGET_COLOR)
	for i in range(state.actors.size()):
		var row:Dictionary=state.actors[i]
		var normal:Vector3=Vector3(row.p).normalized()
		if up.angle_to(normal)*float(state.radius)>range_m:continue
		var shape:Dictionary={} if info.is_empty() else state.get("hurt_bodies",{}).get(int(row.id),{}).duplicate()
		if not str(shape.get("ai_state","")).is_empty():
			enemy_tag(tag_count,int(row.id),int(player.id),shape,normal)
			tag_count+=1
		if float(row.hp)<=0:continue
		var combat:Dictionary=state.combat_actors.get(int(row.id),{})
		for item:Dictionary in combat.get("held_weapons",[]):
			draw_weapon(actors[i],item,sweep,combat.action_direction,normal,row.f)
		if i==0:continue
		var selected:bool=int(row.id)==target_id
		if shape.is_empty():continue
		discovery_sector(terrain,normal,row.f,float(shape.alert_range_m)/float(state.radius),deg_to_rad(shape.view_angle_deg))
		shape["up"]=normal
		capsule(shape,TARGET_COLOR if selected else CAPSULE_COLOR)
		if selected:line(start,shape.b,TARGET_COLOR)
	for arrow:Dictionary in state.arrows:
		var tip:Vector3=arrow.p
		if tip.distance_to(start)<=range_m:
			line(tip-Vector3(arrow.direction)*.35,tip,BOW_COLOR)
	for sample in sweep.debug_samples:
		var a:Vector3=sample.a
		var b:Vector3=sample.b
		line(a,b,BLADE_COLOR)
		var previous:PackedVector3Array=sample.previous
		if previous.size()==2:
			line(previous[0],a,BLADE_COLOR)
			line(previous[1],b,BLADE_COLOR)
	for point:Vector3 in sweep.debug_contacts:
		for axis:Vector3 in [Vector3.RIGHT,Vector3.UP,Vector3.FORWARD]:
			line(point-axis*.08,point+axis*.08,CONTACT_COLOR)
	if not sweep.debug_samples.is_empty():
		capsule(sweep.debug_samples[-1],BLADE_COLOR)
	mesh.surface_end()
