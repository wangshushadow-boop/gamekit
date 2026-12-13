extends VBoxContainer

signal operation_requested(action:int,target:int,rights:int)

const RIGHTS:=["查看","存入","取出","使用","领取","拆除","管理"]
var summary:=Label.new()
var detail:=Label.new()
var create:=Button.new()
var accept:=Button.new()
var leave:=Button.new()
var management:=VBoxContainer.new()
var candidates:=OptionButton.new()
var invite:=Button.new()
var members:=OptionButton.new()
var permissions:Array[CheckBox]=[]
var save:=Button.new()
var remove:=Button.new()
var warning:=Label.new()
var cancel:=Button.new()
var confirm:=Button.new()
var feedback:=Label.new()
var snapshot:Dictionary={}
var busy:=false
var confirming:=0

func _ready()->void:
	custom_minimum_size.x=560
	add_theme_constant_override("separation",12)
	summary.add_theme_font_size_override("font_size",22)
	add_child(summary)
	add_child(detail)
	accept.text="接受邀请"
	accept.pressed.connect(func():submit(accept,3,int(snapshot.invite)))
	add_child(accept)
	create.text="创建公会"
	create.pressed.connect(func():ask(create,1,"创建后你将成为会长，不能自行离会。已有的邀请会失效。"))
	add_child(create)
	leave.text="离开公会"
	leave.pressed.connect(func():ask(leave,4,"离开后将失去公会资产权限，再次加入需要会长邀请。"))
	add_child(leave)
	add_child(management)
	var row:=HBoxContainer.new()
	management.add_child(row)
	candidates.size_flags_horizontal=SIZE_EXPAND_FILL
	row.add_child(candidates)
	invite.text="邀请入会"
	invite.pressed.connect(func():submit(invite,2,selected_id(candidates)))
	row.add_child(invite)
	management.add_child(HSeparator.new())
	management.add_child(members)
	members.item_selected.connect(load_permissions)
	var checks:=HBoxContainer.new()
	management.add_child(checks)
	for title in RIGHTS:
		var check:=CheckBox.new()
		check.text=title
		check.toggled.connect(func(_on):update_controls())
		permissions.append(check)
		checks.add_child(check)
	save.text="保存成员资产权限"
	save.pressed.connect(func():submit(save,5,selected_id(members),selected_rights()))
	management.add_child(save)
	remove.text="移除成员"
	remove.pressed.connect(func():ask(remove,5,"将玩家 %d 移出公会？对方将失去公会资产权限。"%selected_id(members)))
	management.add_child(remove)
	warning.add_theme_color_override("font_color",Color("#ffce79"))
	add_child(warning)
	cancel.text="取消"
	cancel.pressed.connect(cancel_confirmation)
	add_child(cancel)
	confirm.text="确认"
	confirm.pressed.connect(func():submit(confirm,confirming,selected_id(members) if confirming==5 else 0))
	add_child(confirm)
	feedback.autowrap_mode=TextServer.AUTOWRAP_WORD_SMART
	add_child(feedback)
	visibility_changed.connect(cancel_confirmation)
	update_controls()

func selected_id(choice:OptionButton)->int:
	return int(choice.get_item_metadata(choice.selected)) if choice.selected>=0 and choice.get_item_metadata(choice.selected)!=null else 0

func populate(choice:OptionButton,rows:Array,empty:String)->void:
	var selected:=selected_id(choice)
	choice.clear()
	for row in rows:
		var id:=int(row[0]) if row is Array else int(row)
		choice.add_item(("成员 " if choice==members else "同场玩家 ")+str(id))
		choice.set_item_metadata(choice.item_count-1,id)
		if id==selected:choice.select(choice.item_count-1)
	if rows.is_empty():choice.add_item(empty)

func refresh(organization:Dictionary)->void:
	if snapshot==organization:return
	var old:=snapshot
	snapshot=organization
	confirming=0
	var guild:=int(snapshot.get("id",0))
	var invitation:=int(snapshot.get("invite",0))
	var leader:=bool(snapshot.get("leader",false))
	summary.text="公会 %d · %s"%[guild,"会长" if leader else "成员"] if guild else "尚未加入公会"
	if guild:
		var labels:=PackedStringArray()
		for i in RIGHTS.size():
			if int(snapshot.rights)&(1<<i):labels.append(RIGHTS[i])
		detail.text="我的资产权限　"+"、".join(labels)
	else:
		detail.text="公会 %d 邀请你加入。"%invitation if invitation else "可以创建公会，或等待其他会长邀请。"
	accept.visible=invitation!=0
	create.visible=guild==0
	leave.visible=guild!=0 and not leader
	management.visible=leader
	if old.get("candidates")!=snapshot.get("candidates"):
		populate(candidates,snapshot.get("candidates",[]),"暂无可邀请的同场玩家")
	if old.get("members")!=snapshot.get("members"):
		populate(members,snapshot.get("members",[]),"暂无其他成员")
		load_permissions(members.selected)
	update_controls()

func load_permissions(index:int)->void:
	var rights:=int(snapshot.members[index][1]) if selected_id(members) else 0
	for i in permissions.size():permissions[i].set_pressed_no_signal(bool(rights&(1<<i)))
	cancel_confirmation()

func selected_rights()->int:
	var rights:=0
	for i in permissions.size():
		if permissions[i].button_pressed:rights|=1<<i
	return rights

func set_transaction(blocked:bool,notice:String)->void:
	feedback.text=notice
	if busy==blocked:return
	busy=blocked
	cancel_confirmation()

func update_controls()->void:
	var locked:=busy or confirming!=0 or snapshot.is_empty()
	for button in [create,accept,leave]:button.disabled=locked
	candidates.disabled=locked or not selected_id(candidates)
	invite.disabled=candidates.disabled
	members.disabled=locked or not selected_id(members)
	remove.disabled=members.disabled
	for check in permissions:check.disabled=members.disabled
	# 权限为零是移除命令，只能通过单独确认发送。
	save.disabled=members.disabled or not selected_rights() or selected_rights()==int(snapshot.members[members.selected][1])
	for control in [warning,confirm,cancel]:control.visible=confirming!=0

func ask(button:Button,action:int,message:String)->void:
	if button.disabled or not button.is_visible_in_tree():return
	confirming=action
	warning.text=message
	confirm.text="确认"+button.text
	update_controls()

func cancel_confirmation()->void:
	confirming=0
	update_controls()

func submit(button:Button,action:int,target:=0,rights:=0)->void:
	if busy or button.disabled or not button.is_visible_in_tree():return
	cancel_confirmation()
	operation_requested.emit(action,target,rights)
