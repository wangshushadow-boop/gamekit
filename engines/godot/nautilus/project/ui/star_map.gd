extends PanelContainer

signal travel_requested(destination:String)

const SPACE_NAMES:=["地表","太空","室内","副本"]
const STYLES:=["","森林","海洋","沙漠","冰雪"]
const COLORS:=[Color.WHITE,Color("#98bd84"),Color("#79afd2"),Color("#d2aa78"),Color("#d6e2e9")]
const HERE:=Color("#52ead3")
const TARGET:=Color("#ffce79")

var location:=Label.new()
var plot:=Control.new()
var destinations:=ItemList.new()
var search:=LineEdit.new()
var detail:=Label.new()
var feedback:=Label.new()
var travel:=Button.new()
var scene:Array=[]
var planets:Dictionary={}
var entries:Dictionary={}
var selected:=""
var current_planet:=0
var current_instance:=0
var extent:=1.0
var blocked:=false

func _ready()->void:
	var body:=VBoxContainer.new()
	body.custom_minimum_size=Vector2(880,495)
	body.add_theme_constant_override("separation",12)
	add_child(body)
	var header:=HBoxContainer.new()
	body.add_child(header)
	var title:=Label.new()
	title.text="宇宙星图"
	title.add_theme_font_size_override("font_size",23)
	header.add_child(title)
	location.horizontal_alignment=HORIZONTAL_ALIGNMENT_CENTER
	location.size_flags_horizontal=SIZE_EXPAND_FILL
	location.add_theme_color_override("font_color",HERE)
	header.add_child(location)
	var close:=Button.new()
	close.text="关闭"
	close.pressed.connect(hide)
	header.add_child(close)
	var columns:=HBoxContainer.new()
	columns.size_flags_vertical=SIZE_EXPAND_FILL
	columns.add_theme_constant_override("separation",20)
	body.add_child(columns)
	var map:=VBoxContainer.new()
	map.size_flags_horizontal=SIZE_EXPAND_FILL
	columns.add_child(map)
	plot.size_flags_vertical=SIZE_EXPAND_FILL
	plot.draw.connect(draw_plot)
	plot.gui_input.connect(plot_input)
	plot.resized.connect(plot.queue_redraw)
	map.add_child(plot)
	var legend:=Label.new()
	legend.text="X–Z 平面　青环 · 所在星球　金环 · 所选星球"
	legend.horizontal_alignment=HORIZONTAL_ALIGNMENT_CENTER
	map.add_child(legend)
	var info:=VBoxContainer.new()
	info.custom_minimum_size.x=406
	info.add_theme_constant_override("separation",9)
	columns.add_child(info)
	search.placeholder_text="搜索编号、家园、主城、太空、副本或分线"
	search.clear_button_enabled=true
	search.text_changed.connect(func(_text):show_entries())
	info.add_child(search)
	destinations.size_flags_vertical=SIZE_EXPAND_FILL
	destinations.allow_reselect=true
	destinations.item_selected.connect(func(index):select_target(destinations.get_item_metadata(index)))
	info.add_child(destinations)
	detail.custom_minimum_size.y=96
	detail.autowrap_mode=TextServer.AUTOWRAP_WORD_SMART
	info.add_child(detail)
	travel.custom_minimum_size.y=40
	travel.pressed.connect(request_travel)
	info.add_child(travel)
	feedback.add_theme_color_override("font_color",TARGET)
	feedback.autowrap_mode=TextServer.AUTOWRAP_WORD_SMART
	body.add_child(feedback)
	select_target("")

func scene_key(packet:Dictionary)->Array:
	return [packet.get("world_id"),packet.get("instance_id"),packet.get("epoch"),packet.scene_kind]

func changed_scene(packet:Dictionary)->bool:
	return scene!=scene_key(packet)

func refresh(packet:Dictionary)->void:
	var moved:=changed_scene(packet)
	scene=scene_key(packet)
	current_planet=int(packet.get("planet_id",0))
	current_instance=int(packet.get("instance_id",0))
	entries.clear()
	planets.clear()
	extent=1.0
	for row in packet.destinations:
		planets[int(row.id)]=row
		extent=maxf(extent,maxf(absf(row.x),absf(row.z)))
	# 直属入口排在星球前，分线和室内按所属星球排列。
	var local_routes:Dictionary={}
	for row in packet.routes:
		var id:=int(row.planet_id)
		if not planets.has(id):add_route(row)
		else:
			if not local_routes.has(id):local_routes[id]=[]
			local_routes[id].append(row)
	for id in planets:
		var row:Dictionary=planets[id]
		var label:="星球 %d · %s"%[id,STYLES[int(row.style)]]
		if row.home:label+=" · 家园"
		entries["%d 0"%id]={"title":label,"planet":id,"here":int(packet.scene_kind)==0 and id==current_planet}
		for route in local_routes.get(id,[]):add_route(route)
	var here:="0 %d"%current_instance
	var fallback:="%s · %d"%[SPACE_NAMES[int(packet.scene_kind)],current_instance]
	if current_planet:fallback="星球 %d · "%current_planet+fallback
	location.text="当前位置　"+str(entries.get(here,{}).get("title",fallback))
	if moved:
		search.clear()
		if not blocked:feedback.text=""
		selected=here if entries.has(here) else "%d 0"%current_planet
	show_entries()

func add_route(row:Dictionary)->void:
	var kind:=int(row.scene_kind)
	var planet:=int(row.planet_id)
	var instance:=int(row.instance_id)
	var label:String=SPACE_NAMES[kind]
	if kind==0:label="星球 %d 分线"%planet
	elif row.city:label+=" · 主城"
	elif planet:label+=" · 星球 %d"%planet
	entries["0 %d"%instance]={"title":"%s · %d"%[label,instance],"planet":planet,"here":instance==current_instance}

func show_entries()->void:
	var query:=search.text.strip_edges()
	destinations.clear()
	var index:=-1
	for key in entries:
		var row:Dictionary=entries[key]
		if not query.is_empty() and not row.title.contains(query):continue
		var i:=destinations.add_item(row.title)
		destinations.set_item_metadata(i,key)
		if row.here:destinations.set_item_custom_fg_color(i,HERE)
		if key==selected:index=i
	if index>=0:
		destinations.select(index)
		destinations.ensure_current_is_visible()
	select_target(selected if index>=0 else "")

func select_target(key:String)->void:
	selected=key
	if key.is_empty():
		detail.text="请选择目的地" if destinations.item_count else "暂无匹配的目的地"
	else:
		var row:Dictionary=entries[key]
		detail.text=row.title
		if planets.has(row.planet):
			var p:Dictionary=planets[row.planet]
			var owner:="所有者 %d"%int(p.owner_id) if int(p.owner_id) else "无主"
			detail.text+="\n%s · 类型 %d · %s · %s"%[STYLES[int(p.style)],int(p.planet_type_id),owner,"公共" if p.public_access else "非公共"]
			if p.home:detail.text+=" · 家园"
			detail.text+="\nX %d　Y %d　Z %d"%[int(p.x),int(p.y),int(p.z)]
			if p.public_access and key.ends_with(" 0"):
				detail.text+="\n自动选线。与队友会合请指定同一分线。"
	update_travel()
	plot.queue_redraw()

func set_transaction(busy:bool,notice:String)->void:
	# 普通帧没有旅行回执，保留上次拒绝原因供玩家查看。
	if busy==blocked and (not busy or feedback.text==notice):return
	blocked=busy
	feedback.text=notice if busy else ""
	update_travel()

func update_travel()->void:
	var here:bool=entries.get(selected,{}).get("here",false)
	travel.disabled=blocked or here or selected.is_empty()
	travel.text="已在此处" if here else "前往"

func request_travel()->void:
	if travel.disabled or not is_visible_in_tree():return
	set_transaction(true,"正在切换场景")
	travel_requested.emit(selected)

# 只投影目录中的 X、Z 坐标，重叠星球仍可按编号检索。
func point(row:Dictionary)->Vector2:
	return plot.size*.5+Vector2(row.x,row.z)*(minf(plot.size.x,plot.size.y)*.5-18.0)/extent

func draw_plot()->void:
	plot.draw_rect(Rect2(Vector2.ZERO,plot.size),Color("#0e1c2a"))
	var center:=plot.size*.5
	var grid:=Color("#263948")
	for i in range(1,5):plot.draw_arc(center,minf(center.x,center.y)*i*.24,0,TAU,96,grid,1,true)
	plot.draw_line(Vector2(0,center.y),Vector2(plot.size.x,center.y),grid)
	plot.draw_line(Vector2(center.x,0),Vector2(center.x,plot.size.y),grid)
	for row in planets.values():plot.draw_circle(point(row),3.5,COLORS[int(row.style)],true,-1,true)
	if planets.has(current_planet):plot.draw_arc(point(planets[current_planet]),8,0,TAU,32,HERE,2,true)
	var target:int=entries.get(selected,{}).get("planet",0)
	if planets.has(target):plot.draw_arc(point(planets[target]),13,0,TAU,48,TARGET,2,true)

func plot_input(event:InputEvent)->void:
	if not event is InputEventMouseButton or not event.pressed or event.button_index!=MOUSE_BUTTON_LEFT:return
	var nearest:=10.0
	var target:=0
	for row in planets.values():
		var distance:=point(row).distance_to(event.position)
		if distance<nearest:
			nearest=distance
			target=int(row.id)
	if target:
		search.clear()
		selected="%d 0"%target
		show_entries()
