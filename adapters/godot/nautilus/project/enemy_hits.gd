extends Node2D

const BAR_SECONDS := 5.0
const NUMBER_SECONDS := 1.0
var active := {}

func reset()->void:
	active.clear()
	queue_redraw()

func refresh(rows:RefCounted,actors:Array,camera:Camera3D,impacts:Array,dt:float)->void:
	if active.is_empty() and impacts.is_empty():return
	for entry:Dictionary in active.values():
		entry.left-=dt
		for hit:Dictionary in entry.hits:hit.age+=dt
		while not entry.hits.is_empty() and entry.hits.front().age>=NUMBER_SECONDS:
			entry.hits.pop_front()
	for event:Dictionary in impacts:
		var id:=int(event.target_id)
		if id==rows.id_at(0):continue
		if not active.has(id):
			active[id]={"hits":[],"sequence":0}
		var entry:Dictionary=active[id]
		entry.left=BAR_SECONDS
		if event.damage>0:
			var amount:=("%.2f"%float(event.damage)).rstrip("0").trim_suffix(".")
			entry.hits.append({"age":0.0,"text":"-"+amount,"lane":[0,-1,1][entry.sequence%3]})
			entry.sequence+=1
	# 以实例 ID 关联，重生后不会继承上一只敌人的血条。
	var missing:=active.keys()
	for i in range(1,rows.size()):
		var id:int=rows.id_at(i)
		if not active.has(id):continue
		var entry:Dictionary=active[id]
		if entry.left<=0:continue
		missing.erase(id)
		entry.hp=rows.hp_at(i)
		entry.maximum=rows.max_hp_at(i)
		if entry.hp<=0:entry.left=minf(entry.left,NUMBER_SECONDS)
		var up:Vector3=rows.position_at(i)
		var chest:Vector3=actors[i].global_position+up
		entry.visible=camera.is_position_in_frustum(chest) and camera.global_position.distance_to(chest)<60
		if entry.visible:
			entry.head=camera.unproject_position(chest+up*0.95)
			entry.chest=camera.unproject_position(chest)
	for id in missing:active.erase(id)
	queue_redraw()

func caption(p:Vector2,text:String,size_px:int,color:Color)->void:
	var font:=ThemeDB.fallback_font
	p.x-=font.get_string_size(text,HORIZONTAL_ALIGNMENT_LEFT,-1,size_px).x*0.5
	draw_string_outline(font,p,text,HORIZONTAL_ALIGNMENT_LEFT,-1,size_px,4,Color(0.12,0.05,0.06,color.a))
	draw_string(font,p,text,HORIZONTAL_ALIGNMENT_LEFT,-1,size_px,color)

func _draw()->void:
	for entry:Dictionary in active.values():
		if not entry.visible:continue
		var bar:=Rect2(Vector2(entry.head)-Vector2(52,18),Vector2(104,18))
		draw_rect(bar.grow(2),Color("#201d23"))
		draw_rect(bar,Color("#493339"))
		var ratio:=clampf(entry.hp/maxf(entry.maximum,0.001),0,1)
		draw_rect(Rect2(bar.position,Vector2(bar.size.x*ratio,bar.size.y)),Color("#c43d48"))
		caption(bar.get_center()+Vector2(0,5),"%d / %d"%[ceili(entry.hp),ceili(entry.maximum)],13,Color.WHITE)
		for hit:Dictionary in entry.hits:
			var t:float=hit.age/NUMBER_SECONDS
			var rise:=1.0-pow(1.0-t,3)
			var p:Vector2=entry.chest+Vector2(hit.lane*(28+16*rise),-64*rise)
			var clearance:=1.0-smoothstep(25.0,55.0,absf(p.y-bar.get_center().y))
			p.x+=clearance*(78 if hit.lane>=0 else -78)
			var pulse:=sin(PI*minf(t/0.24,1.0))
			caption(p,hit.text,roundi(22+6*pulse),Color(1,0.84,0.45,1.0-smoothstep(0.65,1.0,t)))
