extends Node

var frame=preload("frame.gd").new()
var view=preload("res://world_view.gd").new()
var peer:=StreamPeerTCP.new()
var buffer:=PackedByteArray()
var latest:Dictionary={}
var sequence:=0
var next_input:=0
var deadline:=0
var joined:=false
var login:=VBoxContainer.new()
var hud:=VBoxContainer.new()
var address:=LineEdit.new()
var port:=SpinBox.new()
var code:=LineEdit.new()
var status:=Label.new()
var bag:=OptionButton.new()
var building:=OptionButton.new()
var marker:=Label3D.new()

func button(parent:Control,title:String,callback:Callable)->void:
	var b:=Button.new()
	b.text=title
	b.focus_mode=Control.FOCUS_NONE
	b.pressed.connect(callback)
	parent.add_child(b)

func _ready()->void:
	add_child(view)
	view.add_child(marker)
	marker.billboard=BaseMaterial3D.BILLBOARD_ENABLED
	marker.modulate=Color.AQUAMARINE
	marker.hide()
	var layer:=CanvasLayer.new()
	add_child(layer)
	var panel:=PanelContainer.new()
	layer.add_child(panel)
	panel.position=Vector2(16,16)
	var box:=VBoxContainer.new()
	panel.add_child(box)
	box.add_child(status)
	status.text="局域网双人 · 输入服务器地址和席位码"
	box.add_child(login)
	address.text="127.0.0.1"
	login.add_child(address)
	port.min_value=1
	port.max_value=65535
	port.value=28777
	login.add_child(port)
	code.placeholder_text="OWNER 或 GUEST 对应的加入码"
	code.secret=true
	login.add_child(code)
	button(login,"加入",func():join_server(address.text.strip_edges(),int(port.value),code.text.strip_edges()))
	box.add_child(hud)
	hud.hide()
	var help:=Label.new()
	help.text="W/S 前后 · A/D 转向 · Shift 跑\n左键攻击 · 右键防御 · Q 重击\n空格跳 · V 翻滚 · F 互动\nE 采木 · R 采石 · P 种植"
	hud.add_child(help)
	hud.add_child(bag)
	bag.focus_mode=Control.FOCUS_NONE
	var trade:=HBoxContainer.new()
	hud.add_child(trade)
	button(trade,"换主手",switch_item)
	button(trade,"买种子",func():controls(7))
	button(trade,"卖浆果",func():controls(6))
	var row:=HBoxContainer.new()
	hud.add_child(row)
	row.add_child(building)
	building.focus_mode=Control.FOCUS_NONE
	for title in ["长椅","小屋","仓库","灵田","丹炉"]:building.add_item(title)
	button(row,"制作",func():send("C",str(building.selected+1)))
	button(row,"放置",func():send("B",str(building.selected+1)))
	button(row,"拆最近",remove_nearest)
	button(box,"退出联机",func():get_tree().change_scene_to_file("res://main.tscn"))
	if not frame.start():
		login.hide()
		status.text="无法加载星球数据"

func join_server(host:String,number:int,ticket:String)->void:
	if ticket.length()!=32 or not ticket.is_valid_hex_number():
		status.text="加入码需要 32 位十六进制字符"
		return
	code.text=ticket
	if peer.connect_to_host(host,number)!=OK:
		status.text="无法连接，请检查服务器地址"
		return
	login.hide()
	status.text="正在连接…"
	deadline=Time.get_ticks_msec()+10000

func stop(reason:String)->void:
	peer.disconnect_from_host()
	deadline=0
	joined=false
	sequence=0
	latest={}
	buffer.clear()
	frame.impacts.clear()
	view.hide()
	hud.hide()
	login.show()
	status.text=reason

func send(kind:String,args:String)->void:
	if latest.is_empty():return
	sequence+=1
	if peer.put_data(("%s %d %s\n"%[kind,sequence,args]).to_utf8_buffer())!=OK:stop("发送失败，请重连")

func controls(action:int=0,target:int=0)->void:
	var walk:=int(Input.is_physical_key_pressed(KEY_W))-int(Input.is_physical_key_pressed(KEY_S))
	var steer:=int(Input.is_physical_key_pressed(KEY_D))-int(Input.is_physical_key_pressed(KEY_A))
	var flags:=int(Input.is_key_pressed(KEY_SHIFT))+4*int(Input.is_mouse_button_pressed(MOUSE_BUTTON_RIGHT))
	if not get_window().has_focus():
		walk=0
		steer=0
		flags=0
	send("I","%d %d %d %d %d"%[walk,steer,flags,action,target])

func switch_item()->void:
	if bag.selected>=0 and int(latest.items[bag.selected][5])==0:
		send("S",str(int(latest.items[bag.selected][0])))

func remove_nearest()->void:
	var best:=INF
	var id:=0
	for row in frame.state.buildings:
		var distance:float=frame.state.actors[0].p.distance_to(row.p)
		if distance<best:
			best=distance
			id=row.id
	if id:send("R",str(id))

func _unhandled_input(event:InputEvent)->void:
	if latest.is_empty() or not event.is_pressed() or event.is_echo():return
	if event is InputEventMouseButton and event.button_index==MOUSE_BUTTON_LEFT:controls(3)
	if event is InputEventKey:
		var action:int={KEY_SPACE:4,KEY_V:18,KEY_Q:20,KEY_F:1,KEY_E:10,KEY_R:11,KEY_P:2}.get(event.physical_keycode,0)
		if action:controls(action)

func receive(packet:Dictionary)->void:
	if not frame.apply(packet):
		stop("星球配置不同，请使用同一版本")
		return
	var state:Dictionary=frame.state
	if latest.is_empty() or packet.actors.size()!=latest.actors.size():
		view.show()
		view.rebuild(state,frame.catalog.terrain(),frame.catalog.scenery(),frame.catalog.planets(),not latest.is_empty())
	if latest.is_empty() or latest.items!=packet.items:
		var selected:int=bag.get_item_metadata(bag.selected) if bag.selected>=0 else 0
		bag.clear()
		for row in packet.items:
			bag.add_item("%s ×%d%s"%[row[2],row[3]," · 已装备" if row[4]>=0 else ""])
			bag.set_item_metadata(bag.item_count-1,int(row[0]))
			if int(row[0])==selected:bag.select(bag.item_count-1)
	latest=packet
	hud.show()
	marker.visible=packet.teammate!=0
	marker.text="访客" if packet.seat==1 else "主人"
	var result:String={0:"",24:"已制作",25:"材料不足",26:"位置受阻",27:"已建造",28:"已拆除",31:"需要主人权限"}.get(int(packet.result),"操作未完成")
	status.text="%s · %s · 生命 %d/%d · 金币 %d\n%s"%["主人" if packet.seat==1 else "访客","双人" if marker.visible else "单人在线",state.actors[0].hp,state.actors[0].max_hp,packet.gold,result]
	deadline=Time.get_ticks_msec()+10000

func _process(dt:float)->void:
	if not deadline:return
	peer.poll()
	var now:=Time.get_ticks_msec()
	if now>deadline or peer.get_status() in [StreamPeerTCP.STATUS_ERROR,StreamPeerTCP.STATUS_NONE]:
		stop("连接已断开，请检查服务器、加入码或席位占用")
		return
	if peer.get_status()!=StreamPeerTCP.STATUS_CONNECTED:return
	if not joined:
		joined=true
		peer.set_no_delay(true)
		peer.put_data(("JOIN1 "+code.text+"\n").to_utf8_buffer())
	# 先按字节拆行，避免分包截断 UTF-8 物品名。
	var size:=peer.get_available_bytes()
	if size:
		var data:=peer.get_data(mini(size,1048576))
		if data[0]!=OK:
			stop("读取失败")
			return
		buffer.append_array(data[1])
		var end:=buffer.find(10)
		while end>=0:
			var packet:Variant=JSON.parse_string(buffer.slice(0,end).get_string_from_utf8())
			buffer=buffer.slice(end+1)
			if not packet is Dictionary or not packet.has("teammate"):
				stop("协议不匹配")
				return
			receive(packet)
			end=buffer.find(10)
		if buffer.size()>1048576:stop("数据过长")
	if latest.is_empty():return
	if now>=next_input:
		controls()
		next_input=now+50
	frame.interpolate(dt)
	view.heading=frame.state.actors[0].f
	view.draw_state(frame.state,dt,frame.impacts)
	frame.impacts.clear()
	if marker.visible:marker.global_position=view.actors.back().global_position+frame.state.actors.back().p*2.2
